# Smart Parking System

IoT smart parking assistant built with ESP32, Firebase, and Flutter.

## Components
- **Firmware** — ESP32 Arduino sketch (WebServer + Firebase sync)
- **Admin App** — Flutter Android app for owner monitoring

## Hardware
- ESP32
- HC-SR04 Ultrasonic Sensor
- Green/Yellow/Red LEDs
- Active Buzzer (TMB12A05)

## Setup

### Firmware
1. Open `firmware/` folder
2. **Copy `config.example.h` to `config.h`**:
   ```bash
   cp firmware/config.example.h firmware/config.h
   ```
3. Edit `firmware/config.h` and fill in your credentials:
   - `STA_SSID` — your WiFi network name
   - `STA_PASSWORD` — your WiFi password
   - `FIREBASE_HOST` — your Firebase Realtime Database host
   - `FIREBASE_SECRET` — your Firebase database secret
4. Open `firmware/SmartParking.ino` in Arduino IDE
5. Flash to ESP32

### Admin App
1. Copy `google-services.json` to `admin_app/android/app/`
2. Run `flutter pub get`
3. Run `flutter build apk --release`

## ⚠️ Security
- **DO NOT commit** `firmware/config.h` — it's in `.gitignore`
- **DO NOT commit** `admin_app/android/app/google-services.json` — it's in `.gitignore`
- Always use `config.example.h` as a template for contributors