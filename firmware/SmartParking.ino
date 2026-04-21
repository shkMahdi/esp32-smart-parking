/*
  Smart Parking Time & Billing System

  Pin Layout:
    HC-SR04 TRIG  → GPIO21
    HC-SR04 ECHO  → GPIO22
    Green LED     → GPIO19 (via 220Ω resistor)
    Yellow LED    → GPIO18 (via 220Ω resistor)
    Red LED       → GPIO5  (via 220Ω resistor)
    Buzzer (+)    → GPIO23 (TMB12A05 active buzzer)

  Distance Zones:
    > 15cm → SAFE    (Green LED)
    10-15cm → WARNING (Yellow LED + slow beep)
    <= 10cm → DANGER  (Red LED + fast beep)
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include "config.h"  // Load sensitive credentials from config.h

// Note: Actual credentials are loaded from config.h (not committed to GitHub)

// ─── Pin Definitions ──────────────────────────────────────────────────────────
#define PIN_TRIG       21
#define PIN_ECHO       22
#define PIN_LED_GREEN  19
#define PIN_LED_YELLOW 18
#define PIN_LED_RED    5
#define PIN_BUZZER     23

// ─── Billing Configuration ────────────────────────────────────────────────────
const float RATE_PER_HOUR     = 100.0;
const float OVERSTAY_PER_MIN  = 10.0;
const int   WARNING_MINS_LEFT = 10;
const int   BLINK_INTERVAL_MS = 800;

// ─── Distance Thresholds (cm) ─────────────────────────────────────────────────
const int DIST_SAFE = 15;
const int DIST_WARN = 10;

// ─── Global State ─────────────────────────────────────────────────────────────
WebServer server(80);

float         currentDistance  = 999.0;
String        parkingStatus    = "EMPTY";
bool          isPaid           = false;
unsigned long sessionStart     = 0;
unsigned long paidDuration     = 0;
float         totalPaid        = 0.0;
float         extraCharges     = 0.0;
unsigned long lastBuzzerToggle = 0;
unsigned long lastBlinkToggle  = 0;
bool          buzzerState      = false;
bool          blinkState       = false;
unsigned long lastExtraCharge  = 0;
unsigned long sensorTimestamp  = 0;
unsigned long carPresentSince  = 0;

const unsigned long SENSOR_INTERVAL = 100;

// ─── Distance Measurement ─────────────────────────────────────────────────────
void sensorTick() {
  unsigned long now = millis();
  if (now - sensorTimestamp < SENSOR_INTERVAL) return;

  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long dur = pulseIn(PIN_ECHO, HIGH, 15000);
  currentDistance = (dur == 0) ? 999.0 : (dur * 0.034) / 2.0;
  sensorTimestamp = now;
}

// ─── Proximity Alerts ─────────────────────────────────────────────────────────
void updateProximityAlerts(float dist) {
  if (isPaid || parkingStatus == "OCCUPIED") return;

  unsigned long now = millis();

  if (dist > DIST_SAFE || dist >= 999.0) {
    digitalWrite(PIN_LED_GREEN,  HIGH);
    digitalWrite(PIN_LED_YELLOW, LOW);
    digitalWrite(PIN_LED_RED,    LOW);
    digitalWrite(PIN_BUZZER,     LOW);

  } else if (dist > DIST_WARN) {
    digitalWrite(PIN_LED_GREEN,  LOW);
    digitalWrite(PIN_LED_YELLOW, HIGH);
    digitalWrite(PIN_LED_RED,    LOW);
    if (now - lastBuzzerToggle >= 1000) {
      buzzerState = !buzzerState;
      digitalWrite(PIN_BUZZER, buzzerState ? HIGH : LOW);
      lastBuzzerToggle = now;
    }

  } else {
    digitalWrite(PIN_LED_GREEN,  LOW);
    digitalWrite(PIN_LED_YELLOW, LOW);
    digitalWrite(PIN_LED_RED,    HIGH);
    if (now - lastBuzzerToggle >= 150) {
      buzzerState = !buzzerState;
      digitalWrite(PIN_BUZZER, buzzerState ? HIGH : LOW);
      lastBuzzerToggle = now;
    }
  }
}

// ─── Session LEDs ─────────────────────────────────────────────────────────────
void updateSessionLEDs() {
  if (!isPaid) return;

  unsigned long now      = millis();
  unsigned long elapsed  = now - sessionStart;
  long          remaining = (long)paidDuration - (long)elapsed;

  if (parkingStatus == "ACTIVE") {
    if (remaining > (long)(WARNING_MINS_LEFT * 60000L)) {
      digitalWrite(PIN_LED_GREEN,  HIGH);
      digitalWrite(PIN_LED_YELLOW, LOW);
      digitalWrite(PIN_LED_RED,    LOW);
      digitalWrite(PIN_BUZZER,     LOW);

    } else if (remaining > 0) {
      if (now - lastBlinkToggle >= BLINK_INTERVAL_MS) {
        blinkState = !blinkState;
        digitalWrite(PIN_LED_GREEN, blinkState ? HIGH : LOW);
        lastBlinkToggle = now;
      }
      digitalWrite(PIN_LED_YELLOW, LOW);
      digitalWrite(PIN_LED_RED,    LOW);
      digitalWrite(PIN_BUZZER,     LOW);

    } else {
      parkingStatus   = "EXPIRED";
      extraCharges    = 0.0;
      lastExtraCharge = now;
      digitalWrite(PIN_LED_GREEN, LOW);
    }

  } else if (parkingStatus == "EXPIRED") {
    digitalWrite(PIN_LED_GREEN,  LOW);
    digitalWrite(PIN_LED_YELLOW, LOW);
    digitalWrite(PIN_LED_RED,    HIGH);
    digitalWrite(PIN_BUZZER,     LOW);

    if (now - lastExtraCharge >= 60000UL) {
      extraCharges   += OVERSTAY_PER_MIN;
      lastExtraCharge = now;
    }
  }
}

// ─── Helpers ──────────────────────────────────────────────────────────────────
String getTimeString(unsigned long ms) {
  unsigned long totalSecs = ms / 1000;
  int h = totalSecs / 3600;
  int m = (totalSecs % 3600) / 60;
  int s = totalSecs % 60;
  char buf[12];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", h, m, s);
  return String(buf);
}

// ─── HTTP Handlers ────────────────────────────────────────────────────────────
void handleStatus() {
  StaticJsonDocument<512> doc;

  doc["distance"]      = (currentDistance >= 999.0) ? -1 : (float)((int)(currentDistance * 10)) / 10.0;
  doc["parkingStatus"] = parkingStatus;
  doc["isPaid"]        = isPaid;
  doc["totalPaid"]     = totalPaid;
  doc["extraCharges"]  = extraCharges;
  doc["carDetected"]   = (currentDistance >= 0.0 && currentDistance < 10.0);

  if (parkingStatus == "EXPIRED") {
    unsigned long elapsed  = millis() - sessionStart;
    long overtimeMs        = (long)elapsed - (long)paidDuration;
    doc["overtimeSeconds"] = (overtimeMs > 0) ? (overtimeMs / 1000) : 0;
  } else {
    doc["overtimeSeconds"] = 0;
  }
  doc["overtimeFee"] = extraCharges;

  if (isPaid && sessionStart > 0) {
    unsigned long elapsed   = millis() - sessionStart;
    long          remaining = (long)paidDuration - (long)elapsed;
    doc["elapsed"]      = getTimeString(elapsed);
    doc["remaining"]    = remaining > 0 ? getTimeString((unsigned long)remaining) : "00:00:00";
    doc["paidDuration"] = getTimeString(paidDuration);
    doc["isExpired"]    = (parkingStatus == "EXPIRED");
  } else {
    doc["elapsed"]      = "00:00:00";
    doc["remaining"]    = "00:00:00";
    doc["paidDuration"] = "00:00:00";
    doc["isExpired"]    = false;
  }

  if      (currentDistance >= 999.0 || currentDistance > DIST_SAFE) doc["zone"] = "SAFE";
  else if (currentDistance > DIST_WARN)                              doc["zone"] = "WARNING";
  else                                                               doc["zone"] = "DANGER";

  String out;
  serializeJson(doc, out);
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", out);
}

void handlePay() {
  if (!server.hasArg("plain")) { server.send(400, "text/plain", "No body"); return; }

  StaticJsonDocument<128> doc;
  deserializeJson(doc, server.arg("plain"));

  if (parkingStatus == "EXPIRED") {
    bool overtimePay = doc["overtimePay"] | false;
    if (overtimePay) {
      extraCharges    = 0.0;
      lastExtraCharge = millis(); // FIX: reset accumulation timer after payment
      server.sendHeader("Access-Control-Allow-Origin", "*");
      server.send(200, "application/json", "{\"ok\":true}");
      return;
    } else {
      server.send(400, "application/json", "{\"error\":\"Requires overtimePay=true\"}");
      return;
    }

  } else if (parkingStatus == "ACTIVE") {
    float amount = doc["amount"] | 0.0;
    if (amount <= 0) { server.send(400, "text/plain", "Invalid amount"); return; }

    unsigned long elapsed   = millis() - sessionStart;
    long          remaining = (long)paidDuration - (long)elapsed;
    unsigned long timeLeft  = (remaining > 0) ? (unsigned long)remaining : 0;
    unsigned long newTime   = (unsigned long)((amount / RATE_PER_HOUR) * 3600000.0);
    totalPaid   += amount;
    paidDuration = timeLeft + newTime;
    if (paidDuration < 60000) paidDuration = 60000;

    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"ok\":true}");
    return;

  } else {
    // Fresh booking (EMPTY or OCCUPIED) — duration in minutes
    int minutes = doc["minutes"] | 0;
    if (minutes <= 0) { server.send(400, "text/plain", "Invalid minutes"); return; }

    float amount  = (minutes / 60.0) * RATE_PER_HOUR;
    totalPaid    += amount;
    paidDuration  = (unsigned long)minutes * 60000UL;

    sessionStart    = millis();
    isPaid          = true;
    parkingStatus   = "ACTIVE";
    blinkState      = true;
    lastBlinkToggle = millis();

    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"ok\":true}");
  }
}

void performReset() {
  isPaid          = false;
  sessionStart    = 0;
  paidDuration    = 0;
  totalPaid       = 0.0;
  extraCharges    = 0.0;
  parkingStatus   = "EMPTY";
  blinkState      = false;
  buzzerState     = false;
  carPresentSince = 0;
  digitalWrite(PIN_LED_GREEN,  LOW);
  digitalWrite(PIN_LED_YELLOW, LOW);
  digitalWrite(PIN_LED_RED,    LOW);
  digitalWrite(PIN_BUZZER,     LOW);
}

void handleLeave() {
  if (server.method() != HTTP_POST) { server.send(405, "text/plain", "Method not allowed"); return; }

  if (parkingStatus == "ACTIVE") {
    performReset();
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"ok\":true}");
  } else if (parkingStatus == "EXPIRED") {
    if (extraCharges > 0) {
      server.sendHeader("Access-Control-Allow-Origin", "*");
      server.send(400, "application/json", "{\"error\":\"Pay overtime first\"}");
    } else {
      performReset();
      server.sendHeader("Access-Control-Allow-Origin", "*");
      server.send(200, "application/json", "{\"ok\":true}");
    }
  } else {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(400, "application/json", "{\"error\":\"Not active or expired\"}");
  }
}

void handleReset() {
  performReset();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", "{\"ok\":true}");
}

// ─── Web UI ───────────────────────────────────────────────────────────────────
void handleRoot() {
  String html = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Smart Parking</title>
<style>
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif;
    background: #0f1117;
    color: #e0e0e0;
    min-height: 100vh;
    padding: 16px;
  }

  /* ── Header ── */
  h1 { text-align: center; font-size: 20px; font-weight: 500; color: #fff; margin-bottom: 4px; }
  .subtitle { text-align: center; font-size: 12px; color: #555; margin-bottom: 10px; }
  .conn-badge {
    background: #0f2a0f; border: 0.5px solid #1a5a1a; color: #22cc55;
    font-size: 11px; padding: 3px 10px; border-radius: 20px;
    display: block; text-align: center; width: fit-content;
    margin: 0 auto 16px;
  }

  /* ── Connecting overlay ── */
  .overlay {
    position: fixed; top: 0; left: 0; right: 0; bottom: 0;
    background: rgba(15, 17, 23, 0.92);
    display: flex; flex-direction: column;
    align-items: center; justify-content: center; z-index: 9999;
  }
  .spinner {
    width: 36px; height: 36px;
    border: 3px solid #2a2d3a; border-top: 3px solid #22cc55;
    border-radius: 50%; animation: spin 1s linear infinite;
  }
  @keyframes spin { to { transform: rotate(360deg); } }
  .overlay p { margin-top: 14px; font-size: 13px; color: #555; }

  /* ── Metrics grid ── */
  .grid { display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px; margin-bottom: 14px; }
  .card { background: #1c1e28; border: 0.5px solid #2a2d3a; border-radius: 12px; padding: 14px; }
  .card-label { font-size: 11px; color: #555; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; }
  .card-value { font-size: 22px; font-weight: 500; }
  .zone-SAFE    { color: #22cc55; }
  .zone-WARNING { color: #ffcc00; }
  .zone-DANGER  { color: #ff4444; }
  .status-ACTIVE   { color: #22cc55; }
  .status-EXPIRED  { color: #ff4444; }
  .status-EMPTY    { color: #666; }
  .status-OCCUPIED { color: #ffcc00; }

  /* ── Sections ── */
  .section {
    background: #1c1e28; border: 0.5px solid #2a2d3a;
    border-radius: 12px; padding: 16px; margin-bottom: 14px;
  }
  .section h2 { font-size: 14px; font-weight: 500; margin-bottom: 14px; color: #aaa; }

  /* ── Duration picker (Book section) ── */
  .duration-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin-bottom: 12px; }
  .dur-btn {
    padding: 11px; background: #0f1117; border: 0.5px solid #2a2d3a;
    color: #888; border-radius: 8px; cursor: pointer; font-size: 14px;
    transition: all 0.15s;
  }
  .dur-btn:hover { border-color: #3a3d4a; color: #bbb; }
  .dur-btn.active { background: #22aa44; border-color: #22aa44; color: #fff; }
  .custom-input-wrap { margin-bottom: 12px; }
  .custom-input-wrap input {
    width: 100%; background: #0f1117; border: 0.5px solid #3a3d4a;
    border-radius: 8px; padding: 10px 14px; color: #e0e0e0;
    font-size: 16px; outline: none;
  }
  .custom-input-wrap input:focus { border-color: #4488ff; }

  .cost-row {
    background: #0f1117; border-radius: 8px; padding: 10px 14px;
    font-size: 12px; color: #555; margin-bottom: 12px;
  }
  .cost-row span { color: #22cc55; font-size: 18px; font-weight: 500; }

  /* ── Buttons ── */
  .btn {
    width: 100%; padding: 12px; border-radius: 8px; font-size: 15px;
    font-weight: 500; cursor: pointer; border: none; transition: opacity 0.15s;
  }
  .btn:active { opacity: 0.7; }
  .btn-pay   { background: #22aa44; color: #fff; margin-bottom: 8px; }
  .btn-pay.paid { background: #22cc55; }
  .btn-leave { background: transparent; border: 0.5px solid #ff4444; color: #ff6666; }
  .btn-reset { background: #2a2a2a; color: #888; }
  .rate-note { font-size: 11px; color: #444; margin-top: 8px; text-align: center; }

  /* ── Active session ── */
  .timer-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; margin-bottom: 12px; }
  .t-label { font-size: 10px; color: #555; margin-bottom: 4px; text-transform: uppercase; }
  .t-value { font-size: 16px; font-weight: 500; }

  .countdown-wrap { text-align: center; margin-bottom: 12px; }
  .countdown-label { font-size: 10px; color: #555; text-transform: uppercase; margin-bottom: 6px; }
  #countdown {
    font-size: 40px; font-weight: 700; color: #22cc55;
    font-family: 'Courier New', monospace; letter-spacing: 2px;
  }

  .bar-outer { background: #0f1117; border-radius: 6px; height: 8px; overflow: hidden; margin-bottom: 10px; }
  .bar-inner { height: 100%; border-radius: 6px; transition: width 0.5s, background 0.5s; }
  .bar-ok      { background: #22cc55; }
  .bar-warn    { background: #ffcc00; }
  .bar-expired { background: #ff4444; width: 100% !important; }

  .alert { border-radius: 8px; padding: 10px 14px; font-size: 12px; margin-bottom: 10px; display: none; }
  .alert-warn    { background: #2a2200; border: 0.5px solid #665500; color: #ffcc00; }

  .session-info { margin-bottom: 12px; }
  .info-row { display: flex; justify-content: space-between; padding: 6px 0;
              font-size: 13px; border-bottom: 0.5px solid #1a1c24; }
  .info-row:last-child { border-bottom: none; }
  .info-row label { color: #555; }
  .info-row span { color: #e0e0e0; font-weight: 500; }

  /* ── Overtime section ── */
  .section-overtime { border-color: #4a1a1a; background: #1c1616; }
  .overtime-header {
    font-size: 14px; font-weight: 500; margin-bottom: 14px;
    color: #ff4444; animation: pulse 1.5s infinite;
  }
  @keyframes pulse { 0%, 100% { opacity: 1; } 50% { opacity: 0.55; } }

  .overtime-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-bottom: 12px; }
  .ot-item { background: #0f1117; border-radius: 8px; padding: 12px; text-align: center; }
  .ot-label { font-size: 10px; color: #555; text-transform: uppercase; margin-bottom: 6px; }
  .ot-value { font-size: 24px; font-weight: 700; color: #ff4444; font-family: 'Courier New', monospace; }

  .btn-overtime { background: #8a1a1a; color: #ff9999; margin-bottom: 8px; }
  .btn-overtime:disabled { opacity: 0.5; cursor: not-allowed; }

  /* ── LED strip ── */
  .led-row { display: flex; gap: 20px; justify-content: center; }
  .led-wrap { display: flex; flex-direction: column; align-items: center; gap: 6px; }
  .led { width: 22px; height: 22px; border-radius: 50%; border: 2px solid #222; background: #111; }
  .led-green.on  { background: #22ff55; box-shadow: 0 0 10px #22ff55; }
  .led-yellow.on { background: #ffee00; box-shadow: 0 0 10px #ffee00; }
  .led-red.on    { background: #ff3333; box-shadow: 0 0 10px #ff3333; }
  @keyframes ledBlink {
    0%, 49%  { background: #22ff55; box-shadow: 0 0 10px #22ff55; border-color: #22ff55; }
    50%, 100% { background: #111; box-shadow: none; border-color: #222; }
  }
  .led-green.blink { animation: ledBlink 0.8s infinite; }
  .led-label { font-size: 10px; color: #555; }

  /* ── Leave modal ── */
  .modal {
    position: fixed; top: 0; left: 0; right: 0; bottom: 0;
    background: rgba(0,0,0,0.65);
    display: flex; align-items: flex-end; justify-content: center;
    z-index: 1000;
  }
  .modal-box {
    background: #1c1e28; border: 0.5px solid #2a2d3a;
    border-bottom: none; border-radius: 12px 12px 0 0;
    padding: 20px; width: 100%; max-width: 480px;
  }
  .modal-box p { margin-bottom: 16px; font-size: 14px; color: #aaa; line-height: 1.5; }
  .modal-btns { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
  .btn-cancel  { background: #2a2a2a; color: #888; }
  .btn-confirm { background: #8a1a1a; color: #ff9999; }
</style>
</head>
<body>

<!-- Connecting overlay -->
<div id="connectingOverlay" class="overlay">
  <div class="spinner"></div>
  <p>Connecting to ESP32...</p>
</div>

<!-- Header -->
<h1>Smart Parking System</h1>
<p class="subtitle">IoT Parking Dashboard</p>
<span class="conn-badge">&#9679; Connected to ESP32</span>

<!-- Metrics cards -->
<div class="grid">
  <div class="card">
    <div class="card-label">Distance</div>
    <div class="card-value" id="dist">--</div>
    <div style="font-size:11px;color:#444;margin-top:3px">cm</div>
  </div>
  <div class="card">
    <div class="card-label">Zone</div>
    <div class="card-value zone-SAFE" id="zone">--</div>
  </div>
  <div class="card">
    <div class="card-label">Session</div>
    <div class="card-value status-EMPTY" id="pstatus">EMPTY</div>
  </div>
  <div class="card">
    <div class="card-label">Total Paid</div>
    <div class="card-value" id="paid" style="color:#22cc55">&#2547;0</div>
  </div>
</div>

<!-- BOOK SECTION -->
<div class="section" id="bookSection">
  <h2>Book Your Spot</h2>
  <div class="duration-grid">
    <button class="dur-btn active" onclick="setDuration(30, this)">30 min</button>
    <button class="dur-btn"        onclick="setDuration(60, this)">1 hr</button>
    <button class="dur-btn"        onclick="setDuration(120, this)">2 hr</button>
    <button class="dur-btn"        onclick="setDuration('custom', this)">Custom</button>
  </div>
  <div class="custom-input-wrap" id="customWrap" style="display:none">
    <input type="number" id="customMinutes" min="1" placeholder="Minutes" value="30"
           oninput="onCustomInput()">
  </div>
  <div class="cost-row">Cost: <span id="costDisplay">&#2547;50</span></div>
  <button id="payButton" class="btn btn-pay" onclick="handlePay()">Pay &amp; Book &#2547;50</button>
  <p class="rate-note">Rate: &#2547;100/hr &nbsp;|&nbsp; Overstay: &#2547;10/min</p>
</div>

<!-- ACTIVE SESSION SECTION -->
<div class="section" id="activeSection" style="display:none">
  <h2>Active Session</h2>
  <div class="session-info">
    <div class="info-row"><label>Duration Booked</label><span id="sessionDuration">00:00:00</span></div>
    <div class="info-row"><label>Time Elapsed</label><span id="sessionElapsed">00:00:00</span></div>
    <div class="info-row"><label>Amount Paid</label><span id="sessionPaid">&#2547;0</span></div>
  </div>
  <div class="countdown-wrap">
    <div class="countdown-label">Time Remaining</div>
    <div id="countdown">00:00:00</div>
  </div>
  <div class="bar-outer">
    <div class="bar-inner bar-ok" id="timerbar" style="width:0%"></div>
  </div>
  <div class="alert alert-warn" id="alertWarn">&#9888; Under 10 minutes left! Please top up.</div>
  <button class="btn btn-leave" onclick="showLeaveModal()">Leave Early</button>
</div>

<!-- OVERTIME SECTION -->
<div class="section section-overtime" id="overtimeSection" style="display:none">
  <h2 class="overtime-header">&#9201; OVERTIME</h2>
  <div class="overtime-grid">
    <div class="ot-item">
      <div class="ot-label">Overtime Duration</div>
      <div class="ot-value" id="overtimeDuration">00:00:00</div>
    </div>
    <div class="ot-item">
      <div class="ot-label">Overtime Fee</div>
      <div class="ot-value" id="overtimeFee">&#2547;0</div>
    </div>
  </div>
  <button id="payOvertimeBtn" class="btn btn-overtime" onclick="handlePayOvertime()">
    Pay Overtime &#2547;0
  </button>
  <button id="leaveNowBtn" class="btn btn-leave" onclick="handleLeaveNow()" style="display:none">
    Leave Now
  </button>
</div>

<!-- LED Indicators -->
<div class="section">
  <h2>LED Indicators</h2>
  <div class="led-row">
    <div class="led-wrap">
      <div class="led led-green" id="ledG"></div>
      <div class="led-label">Green</div>
    </div>
    <div class="led-wrap">
      <div class="led led-yellow" id="ledY"></div>
      <div class="led-label">Yellow</div>
    </div>
    <div class="led-wrap">
      <div class="led led-red" id="ledR"></div>
      <div class="led-label">Red</div>
    </div>
  </div>
</div>

<!-- Leave confirmation modal -->
<div id="leaveModal" class="modal" style="display:none">
  <div class="modal-box">
    <p id="leaveModalText">Are you sure you want to leave early?</p>
    <div class="modal-btns">
      <button class="btn btn-cancel"  onclick="hideLeaveModal()">Cancel</button>
      <button class="btn btn-confirm" onclick="confirmLeave()">Yes, Leave</button>
    </div>
  </div>
</div>

<script>
let currentStatus  = null;
let currentMinutes = 30;
let initialized    = false;

// ── Helpers ──────────────────────────────────────────────────────────────────
const toSec = s => s.split(':').reduce((a, v, i) => a + +v * [3600, 60, 1][i], 0);

// ── Duration picker ───────────────────────────────────────────────────────────
function setDuration(val, btn) {
  document.querySelectorAll('.dur-btn').forEach(b => b.classList.remove('active'));
  btn.classList.add('active');
  const wrap = document.getElementById('customWrap');
  if (val === 'custom') {
    wrap.style.display = 'block';
    currentMinutes = parseInt(document.getElementById('customMinutes').value) || 30;
  } else {
    wrap.style.display = 'none';
    currentMinutes = val;
  }
  refreshCost();
}

function onCustomInput() {
  currentMinutes = parseInt(document.getElementById('customMinutes').value) || 1;
  refreshCost();
}

function refreshCost() {
  const cost = Math.round((currentMinutes / 60) * 100);
  document.getElementById('costDisplay').textContent  = '\u09F3' + cost;
  document.getElementById('payButton').textContent    = 'Pay \u0026 Book \u09F3' + cost;
}

// ── Fetch & update ────────────────────────────────────────────────────────────
async function fetchStatus() {
  try {
    const r = await fetch('/api/status');
    const d = await r.json();
    currentStatus = d;
    if (!initialized) {
      document.getElementById('connectingOverlay').style.display = 'none';
      initialized = true;
    }
    updateUI(d);
  } catch(e) { console.warn('fetch error', e); }
}

function updateUI(d) {
  // Metrics cards
  document.getElementById('dist').textContent = d.distance < 0 ? '---' : d.distance;

  const zoneEl = document.getElementById('zone');
  zoneEl.textContent = d.zone;
  zoneEl.className   = 'card-value zone-' + d.zone;

  const psEl = document.getElementById('pstatus');
  psEl.textContent = d.parkingStatus;
  psEl.className   = 'card-value status-' + d.parkingStatus;

  document.getElementById('paid').textContent = '\u09F3' + d.totalPaid.toFixed(0);

  // Section switching
  const bookSec     = document.getElementById('bookSection');
  const activeSec   = document.getElementById('activeSection');
  const overtimeSec = document.getElementById('overtimeSection');

  if (d.parkingStatus === 'EMPTY' || d.parkingStatus === 'OCCUPIED') {
    bookSec.style.display     = 'block';
    activeSec.style.display   = 'none';
    overtimeSec.style.display = 'none';

  } else if (d.parkingStatus === 'ACTIVE') {
    bookSec.style.display     = 'none';
    activeSec.style.display   = 'block';
    overtimeSec.style.display = 'none';
    updateActiveSession(d);

  } else if (d.parkingStatus === 'EXPIRED') {
    bookSec.style.display     = 'none';
    activeSec.style.display   = 'none';
    overtimeSec.style.display = 'block';
    updateOvertime(d);
  }

  updateLEDs(d);
}

function updateActiveSession(d) {
  document.getElementById('sessionDuration').textContent = d.paidDuration;
  document.getElementById('sessionElapsed').textContent  = d.elapsed;
  document.getElementById('sessionPaid').textContent     = '\u09F3' + d.totalPaid.toFixed(0);
  document.getElementById('countdown').textContent       = d.remaining;

  const elSec  = toSec(d.elapsed);
  const pdSec  = toSec(d.paidDuration);
  const pct    = pdSec > 0 ? Math.min(100, (elSec / pdSec) * 100) : 0;
  const remSec = toSec(d.remaining);

  const bar = document.getElementById('timerbar');
  bar.style.width = pct + '%';
  bar.className   = remSec / 60 <= 10 ? 'bar-inner bar-warn' : 'bar-inner bar-ok';

  document.getElementById('alertWarn').style.display =
    (remSec > 0 && remSec / 60 <= 10) ? 'block' : 'none';
}

function updateOvertime(d) {
  const sec = d.overtimeSeconds || 0;
  const h   = Math.floor(sec / 3600);
  const m   = Math.floor((sec % 3600) / 60);
  const s   = sec % 60;
  document.getElementById('overtimeDuration').textContent =
    String(h).padStart(2,'0') + ':' + String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0');
  document.getElementById('overtimeFee').textContent     = '\u09F3' + d.extraCharges.toFixed(0);
  document.getElementById('payOvertimeBtn').textContent  = 'Pay Overtime \u09F3' + d.extraCharges.toFixed(0);
}

// ── LEDs ─────────────────────────────────────────────────────────────────────
function updateLEDs(d) {
  const g = document.getElementById('ledG');
  const y = document.getElementById('ledY');
  const r = document.getElementById('ledR');
  g.className = 'led led-green';
  y.className = 'led led-yellow';
  r.className = 'led led-red';

  if (d.isPaid && d.parkingStatus === 'ACTIVE') {
    const remSec = toSec(d.remaining);
    if (remSec > 0 && remSec / 60 <= 10) {
      g.classList.add('blink');
    } else {
      g.classList.add('on');
    }
  } else if (d.isPaid && d.parkingStatus === 'EXPIRED') {
    r.classList.add('on');
  } else {
    if (d.zone === 'SAFE')    g.classList.add('on');
    if (d.zone === 'WARNING') y.classList.add('on');
    if (d.zone === 'DANGER')  r.classList.add('on');
  }
}

// ── Payment ───────────────────────────────────────────────────────────────────
async function handlePay() {
  const btn = document.getElementById('payButton');
  btn.disabled    = true;
  btn.textContent = '\u2713 Paid';
  btn.classList.add('paid');

  try {
    const res = await fetch('/api/pay', {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body:    JSON.stringify({ minutes: currentMinutes })
    });
    if (!res.ok) throw new Error('Payment failed');
    setTimeout(fetchStatus, 1200);
  } catch(e) {
    alert('Payment failed. Please try again.');
    const cost = Math.round((currentMinutes / 60) * 100);
    btn.disabled    = false;
    btn.textContent = 'Pay \u0026 Book \u09F3' + cost;
    btn.classList.remove('paid');
  }
}

async function handlePayOvertime() {
  const btn = document.getElementById('payOvertimeBtn');
  btn.disabled = true;
  try {
    const res = await fetch('/api/pay', {
      method:  'POST',
      headers: { 'Content-Type': 'application/json' },
      body:    JSON.stringify({ overtimePay: true })
    });
    if (!res.ok) throw new Error('Payment failed');
    btn.style.display = 'none';
    document.getElementById('leaveNowBtn').style.display = 'block';
  } catch(e) {
    alert('Payment failed. Please try again.');
    btn.disabled = false;
  }
}

async function handleLeaveNow() {
  try { await fetch('/api/leave', { method: 'POST' }); fetchStatus(); }
  catch(e) { console.error('Leave error:', e); }
}

// ── Leave modal ───────────────────────────────────────────────────────────────
function showLeaveModal() {
  const d      = currentStatus;
  const remSec = toSec(d.remaining);
  const m      = Math.floor(remSec / 60);
  const s      = remSec % 60;
  document.getElementById('leaveModalText').textContent =
    'You still have ' + String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0') +
    ' remaining. Leave early and forfeit the remaining time?';
  document.getElementById('leaveModal').style.display = 'flex';
}

function hideLeaveModal() {
  document.getElementById('leaveModal').style.display = 'none';
}

async function confirmLeave() {
  hideLeaveModal();
  try { await fetch('/api/leave', { method: 'POST' }); fetchStatus(); }
  catch(e) { console.error('Leave error:', e); }
}

// ── Init ──────────────────────────────────────────────────────────────────────
refreshCost();
fetchStatus();
setInterval(fetchStatus, 500);
</script>
</body>
</html>
)rawhtml";

  server.send(200, "text/html", html);
}

// ─── Setup ────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(PIN_TRIG,       OUTPUT);
  pinMode(PIN_ECHO,       INPUT);
  pinMode(PIN_LED_GREEN,  OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_LED_RED,    OUTPUT);
  pinMode(PIN_BUZZER,     OUTPUT);

  digitalWrite(PIN_TRIG,       LOW);
  digitalWrite(PIN_LED_GREEN,  LOW);
  digitalWrite(PIN_LED_YELLOW, LOW);
  digitalWrite(PIN_LED_RED,    LOW);
  digitalWrite(PIN_BUZZER,     LOW);

  WiFi.softAP(ap_ssid, ap_password);

  Serial.println("\n============================");
  Serial.println("  Smart Parking System");
  Serial.println("============================");
  Serial.print("Hotspot Name : "); Serial.println(ap_ssid);
  Serial.print("Password     : "); Serial.println(ap_password);
  Serial.print("Dashboard    : http://"); Serial.println(WiFi.softAPIP());
  Serial.println("============================\n");

  server.on("/",           HTTP_GET,  handleRoot);
  server.on("/api/status", HTTP_GET,  handleStatus);
  server.on("/api/pay",    HTTP_POST, handlePay);
  server.on("/api/leave",  HTTP_POST, handleLeave);
  server.on("/api/reset",  HTTP_POST, handleReset);
  server.begin();
}

// ─── Loop ─────────────────────────────────────────────────────────────────────
void loop() {
  server.handleClient();
  sensorTick();

  if (currentDistance < 10.0 && currentDistance >= 0) {
    if (carPresentSince == 0) {
      carPresentSince = millis();
    } else if (millis() - carPresentSince >= 30000) {
      if (parkingStatus == "EMPTY") {
        parkingStatus = "OCCUPIED";
        digitalWrite(PIN_LED_GREEN,  LOW);
        digitalWrite(PIN_LED_YELLOW, LOW);
        digitalWrite(PIN_LED_RED,    LOW);
        digitalWrite(PIN_BUZZER,     LOW);
      }
    }
  } else if (currentDistance >= 11.0) {
    // Debounce: only reset on confirmed distance > 11cm
    carPresentSince = 0;
    if (parkingStatus == "OCCUPIED") {
      parkingStatus = "EMPTY";
    }
  }

  if (parkingStatus == "ACTIVE" || parkingStatus == "EXPIRED") {
    updateSessionLEDs();
  } else {
    updateProximityAlerts(currentDistance);
  }
}
