#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <esp_system.h>
#include <esp_random.h>
#include "firebase_certs.h"

// EDIT THESE SIX VALUES
const char* WIFI_SSID = "OnePlus Nord CE 2 Lite 5G";
const char* WIFI_PASSWORD = "AKTM@2231";
const String API_KEY = "AIzaSyBXrZ9tOzhGezDcSBIarrBCWs_II-YeEnk";
const String DB_URL = "https://student-16c22-default-rtdb.firebaseio.com"; // no trailing /
const String DEVICE_EMAIL = "muvvalapraneeth@gmail.com";
const String DEVICE_PASSWORD = "AKTM@2231";

#define SS_PIN 5
#define RST_PIN 27
#define BUZZER 25
MFRC522 rfid(SS_PIN, RST_PIN);
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOK = false;
String token, lastUID;
unsigned long tokenTime = 0, lastScan = 0;
bool timeReady = false;

void screen(String a, String b = "", String c = "") {
  Serial.println(a + " | " + b + " | " + c);
  if (!oledOK) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setTextWrap(false);
  oled.setCursor(0, 5); oled.println(a.substring(0, 21));
  oled.setCursor(0, 25); oled.println(b.substring(0, 21));
  oled.setCursor(0, 45); oled.println(c.substring(0, 21));
  oled.display();
}
void beep(int n) {
  for (int i = 0; i < n; i++) {
    digitalWrite(BUZZER, HIGH); delay(160);
    digitalWrite(BUZZER, LOW); delay(140);
  }
}

bool connectNetwork() {
  if (WiFi.status() != WL_CONNECTED) {
    screen("Connecting WiFi");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(250);
    if (WiFi.status() != WL_CONNECTED) {
      screen("WiFi failed", "Check credentials"); return false;
    }
    Serial.println(WiFi.localIP());
  }
  if (!timeReady || time(nullptr) < 1700000000) {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    unsigned long start = millis();
    while (time(nullptr) < 1700000000 && millis() - start < 20000) delay(250);
    timeReady = time(nullptr) >= 1700000000;
    if (!timeReady) { screen("Time sync failed", "Check internet"); return false; }
  }
  return true;
}

// Authenticated TLS: never disable certificate verification.
int httpsRequest(const String& method, const String& url, const String& body, String& response) {
  WiFiClientSecure tls;
  tls.setCACert(FIREBASE_CA_CERTS);
  HTTPClient http;
  if (!http.begin(tls, url)) return -1;
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  http.addHeader("Content-Type", "application/json");
  int code;
  if (method == "GET") code = http.GET();
  else if (method == "POST") code = http.POST(body);
  else code = http.sendRequest("PATCH", body);
  response = code > 0 ? http.getString() : "";
  if (code < 0) Serial.printf("HTTPS transport error: %d\n", code);
  http.end();
  return code;
}

bool ensureLogin() {
  if (!connectNetwork()) return false;
  if (token.length() && millis() - tokenTime < 3000000UL) return true;
  JsonDocument credentials;
  credentials["email"] = DEVICE_EMAIL;
  credentials["password"] = DEVICE_PASSWORD;
  credentials["returnSecureToken"] = true;
  String payload, response;
  serializeJson(credentials, payload);
  int code = httpsRequest("POST",
      "https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=" + API_KEY,
      payload, response);
  if (code != 200) {
    Serial.printf("Firebase sign-in HTTP %d\n", code);
    // Do not print passwords or auth tokens.
    screen("Firebase login failed", String(code)); return false;
  }
  JsonDocument result;
  if (deserializeJson(result, response)) return false;
  token = result["idToken"] | "";
  tokenTime = millis();
  if (!token.length()) return false;
  Serial.println("Firebase authenticated");
  return true;
}

bool readPath(const String& path, JsonDocument& doc) {
  String response;
  int code = httpsRequest("GET", DB_URL + "/" + path + ".json?auth=" + token, "", response);
  if (code == 401) token = "";
  if (code != 200) {
    Serial.printf("Read %s HTTP %d\n", path.c_str(), code); return false;
  }
  return !deserializeJson(doc, response);
}

String makeID() {
  char id[30];
  snprintf(id, sizeof(id), "%08lx-%08lx-%08lx",
           (unsigned long)time(nullptr), (unsigned long)esp_random(), (unsigned long)esp_random());
  return String(id);
}

void processCard(const String& uid) {
  screen("Checking card", uid);
  if (!ensureLogin()) { beep(3); return; }

  JsonDocument student, state;
  if (!readPath("students/" + uid, student) || !readPath("tracking/" + uid, state)) {
    screen("Database read failed", "No action recorded"); beep(3); return;
  }

  bool known = student.is<JsonObject>() && student["name"].is<const char*>() && student["roll"].is<const char*>();
  String name = known ? String(student["name"].as<const char*>()) : "Unknown Student";
  String roll = known ? String(student["roll"].as<const char*>()) : "";
  bool permission = known && (student["permission"] | false);
  bool outside = state["outside"] | false;
  int totalOut = state["totalOut"] | 0;
  int totalIn = state["totalIn"] | 0;
  String activeTrip = state["activeTrip"] | "";
  String eventId = makeID(), action, tripId;
  // Default location is IN. Returning is always permitted for a registered student.
  if (!known) action = "UNREGISTERED";
  else if (outside && activeTrip.length()) { action = "IN"; tripId = activeTrip; totalIn++; }
  else if (outside) { screen("Tracking data error", "Contact faculty"); beep(3); return; }
  else if (!permission) action = "DENIED";
  else { action = "OUT"; tripId = eventId; totalOut++; }

  // Multi-path update is atomic: event, counts, current location and trip remain consistent.
  JsonDocument changes;
  JsonObject event = changes["logs/" + eventId].to<JsonObject>();
  event["uid"] = uid; event["name"] = name; event["roll"] = roll;
  event["action"] = action; event["permission"] = permission;
  event["totalOut"] = totalOut; event["totalIn"] = totalIn;
  event["tripId"] = tripId;
  event["timestamp"][".sv"] = "timestamp";

  String track = "tracking/" + uid + "/";
  if (action == "OUT") {
    changes[track + "outside"] = true;
    changes[track + "totalOut"] = totalOut;
    changes[track + "totalIn"] = totalIn;
    changes[track + "activeTrip"] = tripId;
    changes[track + "lastOut"][".sv"] = "timestamp";
    String path = "trips/" + tripId;
    JsonObject trip = changes[path].to<JsonObject>();
    trip["uid"] = uid; trip["name"] = name; trip["roll"] = roll;
    trip["number"] = totalOut; trip["permissionAtExit"] = true;
    trip["outTime"][".sv"] = "timestamp";
    trip["state"] = "OUT";
  } else if (action == "IN") {
    changes[track + "outside"] = false;
    changes[track + "totalIn"] = totalIn;
    changes[track + "activeTrip"] = "";
    changes[track + "lastIn"][".sv"] = "timestamp";
    String tripPath = "trips/" + tripId + "/";
    changes[tripPath + "inTime"][".sv"] = "timestamp";
    changes[tripPath + "state"] = "IN";
  }

  String payload, response;
  serializeJson(changes, payload);
  int code = httpsRequest("PATCH", DB_URL + "/.json?auth=" + token + "&print=silent", payload, response);
  if (code == 401) token = "";
  if (code != 200 && code != 204) {
    // On timeout the request may have committed; verify by reading the unique event.
    JsonDocument saved;
    if (!readPath("logs/" + eventId, saved) || (saved["action"] | String("")) != action) {
      Serial.printf("Save uncertain HTTP %d\n", code);
      screen("Save not confirmed", "Check dashboard", "Do not tap again yet");
      beep(3); return;
    }
  }

  if (action == "OUT") { screen("PERMISSION GRANTED", name, "OUT #" + String(totalOut)); beep(1); }
  else if (action == "IN") { screen("WELCOME BACK - IN", name, "IN #" + String(totalIn)); beep(2); }
  else if (action == "DENIED") { screen("PERMISSION DENIED", name, "Contact faculty"); beep(3); }
  else { screen("UNREGISTERED CARD", uid, "Register online"); beep(3); }
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER, OUTPUT); digitalWrite(BUZZER, LOW);
  SPI.begin(18, 19, 23, SS_PIN);
  rfid.PCD_Init(); delay(100); rfid.PCD_DumpVersionToSerial();
  Wire.begin(21, 22);
  oledOK = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  screen("STUDENT PERMISSION", "Starting...");
  if (ensureLogin()) { screen("System ready", "Scan RFID card"); beep(1); }
  else screen("Not connected", "Scan to retry");
}

void loop() {
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) { delay(30); return; }
  String uid;
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 16) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
  // Suppress immediate duplicate reads. Remove the card before tapping again.
  if (uid == lastUID && millis() - lastScan < 3500UL) return;
  Serial.println("Card UID: " + uid);
  processCard(uid);
  lastUID = uid; lastScan = millis();
  delay(2200);
  screen("STUDENT PERMISSION", "Scan RFID card");
}
