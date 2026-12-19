# GateTrack — Smart Student Permission Tracking System

## What you need
Your existing ESP32 Dev Module, RC522, five RFID cards and blue tag, SSD1306 128×64 I2C OLED, two-pin buzzer, jumper wires, breadboard, USB data cable, Wi-Fi and a free Firebase project. No Flask, Python, Node.js, or hosted backend is required.

## 1. Connections (already tested by you)
Power off before changing wires. RC522 uses 3.3 V ONLY.

| RC522 | ESP32 |
|---|---|
| SDA / SS | GPIO5 |
| SCK | GPIO18 |
| MOSI | GPIO23 |
| MISO | GPIO19 |
| IRQ | Not connected |
| RST | GPIO27 |
| 3.3V | 3.3V |
| GND | GND |

| OLED | ESP32 |
|---|---|
| SDA | GPIO21 |
| SCL | GPIO22 |
| VCC | 3.3V |
| GND | GND |

Low-current 3.3V active piezo buzzer: positive to GPIO25, negative to GND. If it is magnetic, 5V, or requires more GPIO current, use a transistor driver and appropriate protection. The code expects an active buzzer (digital HIGH sounds it). All grounds must be common.

## 2. Create Firebase (about 10–15 minutes)
1. Visit https://console.firebase.google.com/ and create a project.
2. Build → Realtime Database → Create database → choose a region → Start in locked mode. Copy its exact URL (region-dependent), without the final slash. Do not use Firestore or public read/write rules.
3. Build → Authentication → Get started → Sign-in method → Email/Password → Enable and Save.
4. Authentication → Users → Add user. Create a **faculty** email/password account and a different **ESP32 device** email/password account. Use strong different passwords. Copy each user's UID (not the email). They are required for the database rules. Do not paste passwords into chat or GitHub.
5. Realtime Database → Rules: open firebase-rules.json in this project, replace EVERY occurrence of FACULTY_UID and DEVICE_UID with the actual UID of each appropriate user. Paste the entire JSON, then click Publish.
6. Project Settings (gear) → General → Your apps → Web icon (</>) → give it a name → Register app. Copy the firebaseConfig object. The Web API key, authDomain, databaseURL, projectId and appId are needed below. If databaseURL is missing from that object, use the URL copied directly in step 2.
7. Authentication → Settings → Authorized domains: if needed, add localhost or 127.0.0.1 (use the host your Live Server uses).

No manual folders/tables need to be created in Firebase. The devices create students, tracking, trips and logs automatically.

## 3. Configure/upload ESP32
1. Arduino IDE → Library Manager: MFRC522 by GithubCommunity (1.4.12), Adafruit GFX Library, Adafruit SSD1306, ArduinoJson by Benoit Blanchon (version 7.x). You already installed most of these. Keep the existing WiFi, SPI, Wire, HTTPClient libraries from the ESP32 core.
2. Extract the ZIP. Open StudentPermission/StudentPermission.ino in Arduino IDE. Keep firebase_certs.h in the SAME sketch folder (Arduino IDE loads it automatically).
3. At the top of the sketch replace SIX placeholders: WIFI_SSID, WIFI_PASSWORD, API_KEY, DB_URL, DEVICE_EMAIL, DEVICE_PASSWORD. Use the device account, not faculty.
4. Board: ESP32 Dev Module. Upload speed: 115200. Select the connected COM port (previously COM4). Press BOOT during Connecting if necessary. Upload.
5. Open Serial Monitor at 115200. Expect firmware version 0x91/0x92, Firebase authenticated and System ready. A scanned, unregistered card also gives its UID and appears in the logs after Firebase writes succeed.
6. If a network error occurs, check Wi-Fi credentials, 2.4 GHz Wi-Fi, internet/NTP, device account, and the DB URL/rules. The included public CA roots verify TLS; if TLS fails because the server uses a different CA, update the public roots rather than disabling verification. The device renews its token before expiry. Never commit the device Wi-Fi or account password.

## 4. Open the dashboard
1. Open index.html in VS Code.
2. Find the configuration block below "EDIT ONLY THIS CONFIGURATION AND FACULTY_UID". Replace the exact five firebaseConfig values, and FACULTY_UID with the faculty user's UID.
3. Install/use VS Code Live Server. Right click index.html → Open with Live Server. Example URL: http://127.0.0.1:5500/index.html.
4. Sign in with the **faculty** email/password. Wait for Firebase connected. The website requires internet connectivity to load Firebase and the SheetJS Excel library. No local server other than Live Server is necessary.
5. Register the six cards (use actual RFID UIDs):
   - Student 1, roll 101, UID of first white card.
   - Student 2, roll 102, UID of second white card.
   - Student 3, roll 103, UID of third white card.
   - Student 4, roll 104, UID of fourth white card.
   - Student 5, roll 105, UID of fifth white card.
   - Student 6, roll 106, UID of blue tag.
   New students are assumed IN and denied by default. The system does not verify physical location; confirm the initial location with the student.
6. Click Approve for Student 1, Deny for Student 2. Tap Student 1: OUT #1. Remove card, wait until the ready screen, then wait at least 4 seconds after the previous scan result; tap again: IN #1. Tap again later: OUT #2. Student 2 initially inside: DENIED, no exit count increase.
7. If faculty denies an outside student, the next tap still records IN. Permission remains valid for future exits until faculty changes it (not one-time).
8. Click Download Excel (.xlsx) to save Student_Permission_Records.xlsx with Students, Trips, and Scan History worksheets. If SheetJS cannot load, Download trips CSV still works. Firebase is the continuously stored record; the downloaded workbook is a snapshot. Download again for the latest data.

## Firebase paths
- students/{UID}: name, roll, permission (faculty account writes)
- tracking/{UID}: outside, totalOut, totalIn, activeTrip, lastOut, lastIn (device writes)
- trips/{TRIP_ID}: uid, name, roll, number, permissionAtExit, outTime, optional inTime, state (device writes)
- logs/{EVENT_ID}: uid, name, roll, action, permission, timestamp, totalOut, totalIn, tripId (device writes)

All successful scan and trip timestamps are generated by Firebase in milliseconds. The dashboard and workbook render them in IST. Trip duration is elapsed minutes. Counts are lifetime, not daily. Denials do not change counts. Unknown and denied attempts are retained in Scan History.

## Important prototype limitations
One reader alternates OUT and IN based on saved state; it cannot sense actual travel direction, and students must tap exactly once per crossing. Remove the card; don't tap repeatedly. A single ESP32 reader is assumed. Do not manually edit tracking, trips or logs. If a network failure reports "Save not confirmed", check the dashboard before scanning the same card again, since communication may have failed after a commit. The ESP32 does not act on stale/offline permissions and has no offline storage. UID-only RFID cards can be copied and are not secure credentials for a real campus access-control system. Restrict database access, use sample student data for demos, and never publish private student records or credentials.

Software checks: JSON syntax, dashboard JavaScript syntax, and sample data/export mapping checked locally. The ESP32 firmware and actual Firebase login, permissions, TLS and .xlsx download must be tested on your own configured board/project.

References:
- https://firebase.google.com/docs/reference/rest/auth/
- https://firebase.google.com/docs/database/rest/save-data
- https://docs.sheetjs.com/docs/installation/standalone/
