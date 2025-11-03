/*
  ESP8266 AP + WebForm + EEPROM storage + RGB LED + Long-press Reset
  SSID: PILAB-GPS
  PASS: pilab@123
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>

#define PIN_R 5     // Red
#define PIN_G 16    // Green
#define PIN_B 4     // Blue
#define PIN_BUTTON 12  // Push Button

#define EEPROM_SIZE 512
#define EEPROM_MAGIC_ADDR 0
#define EEPROM_LEN_ADDR 4
#define EEPROM_DATA_ADDR 6

const uint32_t EEPROM_MAGIC = 0xA5A55A5A;

ESP8266WebServer server(80);

bool hasConfig = false;
String configJson = "";

// Blink
unsigned long lastBlink = 0;
bool blinkState = false;
const unsigned long BLINK_INTERVAL = 500;

// Button
unsigned long buttonPressStart = 0;
bool buttonWasPressed = false;
const unsigned long BUTTON_HOLD_MS = 3000;

void setup() {
  Serial.begin(115200);
  delay(100);

  pinMode(PIN_R, OUTPUT);
  pinMode(PIN_G, OUTPUT);
  pinMode(PIN_B, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  setColor(false, false, false);

  EEPROM.begin(EEPROM_SIZE);
  delay(10);

  hasConfig = loadConfigFromEEPROM();

  if (!hasConfig) {
    Serial.println("No config found. Starting AP setup mode.");
    setColor(true, false, false); // Solid RED
    startAPMode();
  } else {
    Serial.println("Config found:");
    Serial.println(configJson);
    setColor(false, false, true); // Blue ON first
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleNotFound);

  server.begin();
  Serial.println("HTTP Server started");
}

void loop() {
  server.handleClient();

  int b = digitalRead(PIN_BUTTON);

  if (b == LOW) {
    if (!buttonWasPressed) {
      buttonWasPressed = true;
      buttonPressStart = millis();
    } else {
      if (millis() - buttonPressStart >= BUTTON_HOLD_MS) {
        Serial.println("Button held 3s → Factory Reset");
        clearConfigEEPROM();
        delay(300);
        ESP.restart();
      }
    }
  } else {
    buttonWasPressed = false;
  }

  if (hasConfig) {
    unsigned long now = millis();
    if (now - lastBlink >= BLINK_INTERVAL) {
      lastBlink = now;
      blinkState = !blinkState;
      if (blinkState) setColor(false, false, true);
      else setColor(false, false, false);
    }
  }
}

void startAPMode() {
  Serial.println("Starting AP...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP("PILAB-GPS", "pilab@123");
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
}

void handleRoot() {
  String page = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>"
                "<style>body{font-family:Arial;padding:10px;}label{display:block;margin-top:8px;}input{width:100%;padding:8px;}button{margin-top:12px;padding:10px 16px;}</style>"
                "</head><body>";

  page += "<h2>PILAB-GPS Setup</h2>";
  page += "<form method='POST' action='/save'>";

  page += "<label>Vehicle Number (required)</label>";
  page += "<input type='text' name='vehicle' required value='" + getJsonValue(configJson, "vehicle") + "'>";

  page += "<label>RTMP Link 1 (required)</label>";
  page += "<input type='text' name='rtmp1' required value='" + getJsonValue(configJson, "rtmp1") + "'>";

  page += "<label>RTMP Link 2</label>";
  page += "<input type='text' name='rtmp2' value='" + getJsonValue(configJson, "rtmp2") + "'>";

  page += "<label>RTMP Link 3</label>";
  page += "<input type='text' name='rtmp3' value='" + getJsonValue(configJson, "rtmp3") + "'>";

  page += "<label>RTMP Link 4</label>";
  page += "<input type='text' name='rtmp4' value='" + getJsonValue(configJson, "rtmp4") + "'>";

  page += "<button type='submit'>Submit & Restart</button>";
  page += "</form><hr><p>To factory reset, hold button (GPIO12) for 3 seconds.</p></body></html>";

  server.send(200, "text/html", page);
}

void handleSave() {
  if (!server.hasArg("vehicle") || server.arg("vehicle") == "" ||
      !server.hasArg("rtmp1") || server.arg("rtmp1") == "") {
    server.send(400, "text/plain", "Vehicle & RTMP1 required");
    return;
  }

  String j = "{";
  j += "\"vehicle\":\"" + escapeJson(server.arg("vehicle")) + "\",";
  j += "\"rtmp1\":\"" + escapeJson(server.arg("rtmp1")) + "\",";
  j += "\"rtmp2\":\"" + escapeJson(server.arg("rtmp2")) + "\",";
  j += "\"rtmp3\":\"" + escapeJson(server.arg("rtmp3")) + "\",";
  j += "\"rtmp4\":\"" + escapeJson(server.arg("rtmp4")) + "\"";
  j += "}";

  if (saveConfigToEEPROM(j)) {
    server.send(200, "text/html", "<h3>Saved! Restarting...</h3>");
    delay(1200);
    ESP.restart();
  } else {
    server.send(500, "text/plain", "Error saving config");
  }
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

bool saveConfigToEEPROM(const String &s) {
  if (s.length() + EEPROM_DATA_ADDR + 4 > EEPROM_SIZE) return false;

  EEPROM.put(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
  uint16_t len = s.length();
  EEPROM.put(EEPROM_LEN_ADDR, len);

  for (uint16_t i = 0; i < len; i++) EEPROM.write(EEPROM_DATA_ADDR + i, s[i]);

  EEPROM.commit();

  configJson = s;
  hasConfig = true;
  Serial.println("Config saved to EEPROM");
  return true;
}

bool loadConfigFromEEPROM() {
  uint32_t magic;
  EEPROM.get(EEPROM_MAGIC_ADDR, magic);
  if (magic != EEPROM_MAGIC) return false;

  uint16_t len;
  EEPROM.get(EEPROM_LEN_ADDR, len);
  if (len == 0 || len > EEPROM_SIZE - EEPROM_DATA_ADDR) return false;

  char buf[500];
  for (uint16_t i = 0; i < len; i++) buf[i] = EEPROM.read(EEPROM_DATA_ADDR + i);
  buf[len] = 0;

  configJson = String(buf);
  return true;
}

void clearConfigEEPROM() {
  EEPROM.put(EEPROM_MAGIC_ADDR, 0);
  EEPROM.put(EEPROM_LEN_ADDR, 0);
  for (int i = EEPROM_DATA_ADDR; i < EEPROM_SIZE; i++) EEPROM.write(i, 0);
  EEPROM.commit();
}

void setColor(bool r, bool g, bool b) {
  digitalWrite(PIN_R, r ? HIGH : LOW);
  digitalWrite(PIN_G, g ? HIGH : LOW);
  digitalWrite(PIN_B, b ? HIGH : LOW);
}

String getJsonValue(const String &json, const char *key) {
  if (json.length() == 0) return "";
  String k = "\"" + String(key) + "\"";
  int pos = json.indexOf(k);
  if (pos < 0) return "";
  int colon = json.indexOf(':', pos);
  int q1 = json.indexOf('"', colon + 1);
  int q2 = json.indexOf('"', q1 + 1);
  return json.substring(q1 + 1, q2);
}

String escapeJson(const String &s) {
  String o;
  for (char c : s) {
    if (c == '\\' || c == '"') o += '\\';
    o += c;
  }
  return o;
}
