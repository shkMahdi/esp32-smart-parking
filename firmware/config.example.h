/*
  Configuration Template for Smart Parking Firmware
  
  INSTRUCTIONS:
  1. Copy this file and rename it to "config.h"
  2. Fill in your actual credentials
  3. config.h will be ignored by Git (never committed)
  4. Keep config.example.h in your repo as a template
*/

#ifndef CONFIG_H
#define CONFIG_H

// ─── WiFi Station Credentials ─────────────────────────────────────────────────
const char* STA_SSID     = "YOUR_WIFI_SSID";        // Your WiFi network name
const char* STA_PASSWORD = "YOUR_WIFI_PASSWORD";    // Your WiFi password

// ─── Firebase Configuration ───────────────────────────────────────────────────
const char* FIREBASE_HOST   = "YOUR_PROJECT.firebaseio.com";  // Firebase Realtime DB host
const char* FIREBASE_SECRET = "YOUR_FIREBASE_SECRET";         // Firebase database secret

// ─── Hotspot Configuration ────────────────────────────────────────────────────
// (Optional: Local hotspot for direct access without WiFi)
const char* AP_SSID     = "SmartParking";
const char* AP_PASSWORD = "parking123";

#endif // CONFIG_H
