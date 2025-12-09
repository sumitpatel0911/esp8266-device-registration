/*
  PILAB GPS - ESP8266 Setup Web UI (iOS style + Captive Portal)

  - AP: PILAB-GPS / pilab123
  - Config saved as JSON in EEPROM
  - On boot:
      * if config exists -> connect to saved WiFi
      * else -> start AP + captive portal
  - Hold GPIO4 (active LOW) for 3s -> clear EEPROM & restart
  - Web UI:
      * iOS-like card
      * Custom WiFi dropdown with signal strength bars
      * Save via AJAX (no page change)
      * Saving overlay + toast notification
  - Captive Portal:
      * DNSServer forces all domains to AP IP (192.168.4.1)
      * Any URL returns setup page and many phones show "Sign in to Wi-Fi network"
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>
#include <DNSServer.h>

#define EEPROM_SIZE       1024
#define EEPROM_MAGIC_ADDR 0
#define EEPROM_LEN_ADDR   4
#define EEPROM_DATA_ADDR  6
const uint32_t EEPROM_MAGIC = 0xABCD1234;

#define FORMAT_BUTTON 4   // GPIO4 push button (active LOW)

// DNS captive portal
const byte DNS_PORT = 53;
DNSServer dnsServer;

ESP8266WebServer server(80);
String savedConfig = "";
bool hasData = false;

/* ================== Utility: Save / Load / Clear ================== */

bool saveConfig(const String &data) {
  Serial.println("[SAVE] Writing config to EEPROM...");
  if (data.length() + EEPROM_DATA_ADDR + 4 > EEPROM_SIZE) {
    Serial.println("[SAVE] ERROR: Data too large to store!");
    return false;
  }
  EEPROM.put(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
  uint16_t len = data.length();
  EEPROM.put(EEPROM_LEN_ADDR, len);
  for (uint16_t i = 0; i < len; i++) {
    EEPROM.write(EEPROM_DATA_ADDR + i, data[i]);
  }
  EEPROM.commit();
  savedConfig = data;
  Serial.print("[SAVE] Saved JSON: ");
  Serial.println(savedConfig);
  return true;
}

bool loadConfig() {
  Serial.println("[LOAD] Checking EEPROM for saved config...");
  uint32_t magic;
  EEPROM.get(EEPROM_MAGIC_ADDR, magic);
  if (magic != EEPROM_MAGIC) {
    Serial.println("[LOAD] No valid config (magic mismatch).");
    return false;
  }
  uint16_t len;
  EEPROM.get(EEPROM_LEN_ADDR, len);
  if (len == 0 || len > EEPROM_SIZE - EEPROM_DATA_ADDR) {
    Serial.println("[LOAD] Invalid length stored in EEPROM.");
    return false;
  }
  char *buf = (char *)malloc(len + 1);
  if (!buf) {
    Serial.println("[LOAD] malloc failed!");
    return false;
  }
  for (int i = 0; i < len; i++) {
    buf[i] = EEPROM.read(EEPROM_DATA_ADDR + i);
  }
  buf[len] = 0;
  savedConfig = String(buf);
  free(buf);
  Serial.print("[LOAD] Loaded Config: ");
  Serial.println(savedConfig);
  return true;
}

void clearConfig() {
  Serial.println("[RESET] Clearing EEPROM (magic -> 0) ...");
  EEPROM.put(EEPROM_MAGIC_ADDR, (uint32_t)0);
  EEPROM.put(EEPROM_LEN_ADDR, (uint16_t)0);
  for (int i = EEPROM_DATA_ADDR; i < EEPROM_SIZE; i++) {
    EEPROM.write(i, 0);
  }
  EEPROM.commit();
  savedConfig = "";
  Serial.println("[RESET] EEPROM cleared. Restarting...");
  delay(400);
  ESP.restart();
}

/* ================== Button handling (GPIO4) ================== */

void checkButton() {
  static unsigned long pressedAt = 0;
  static bool resetTriggered = false;

  if (digitalRead(FORMAT_BUTTON) == LOW) {
    if (pressedAt == 0) {
      pressedAt = millis();
    } else if (!resetTriggered && millis() - pressedAt >= 3000) {
      Serial.println("[BUTTON] Hold detected >3s - performing factory reset.");
      resetTriggered = true;
      clearConfig();
    }
  } else {
    pressedAt = 0;
    resetTriggered = false;
  }
}

/* ================== Helper: extract field from stored JSON ================== */

String extractJsonField(const String &json, const String &key) {
  int p = json.indexOf("\"" + key + "\":\"");
  if (p < 0) return "";
  int start = p + key.length() + 4;
  int end = json.indexOf('"', start);
  if (end < 0) return "";
  return json.substring(start, end);
}

/* ================== Escape JSON & HTML strings ================== */

String escapeJson(const String &s) {
  String r = s;
  r.replace("\\", "\\\\");
  r.replace("\"", "\\\"");
  return r;
}

String escapeHtml(const String &s) {
  String r = s;
  r.replace("&", "&amp;");
  r.replace("<", "&lt;");
  r.replace(">", "&gt;");
  r.replace("\"", "&quot;");
  r.replace("'", "&#39;");
  return r;
}

/* ================== Web UI (iOS style + WiFi dropdown) ================== */

String makeSetupPage() {
  int n = WiFi.scanNetworks();

  // Build WiFi items with signal strength
  String selectedWifi = escapeHtml(extractJsonField(savedConfig, "wifi_ssid"));
  String wifiItems = "";

  if (n <= 0) {
    wifiItems = "<div class='wifi-empty'>No Wi-Fi networks found</div>";
  } else {
    for (int i = 0; i < n; ++i) {
      String ss = WiFi.SSID(i);
      ss = escapeHtml(ss);
      int32_t rssi = WiFi.RSSI(i);

      // RSSI -> 1–4 bars
      int bars = 1;
      if (rssi >= -60)      bars = 4;
      else if (rssi >= -70) bars = 3;
      else if (rssi >= -80) bars = 2;
      else                  bars = 1;

      String activeClass = (ss == selectedWifi) ? " wifi-item-active" : "";
      wifiItems += "<div class='wifi-item" + activeClass + "' data-ssid='" + ss + "'>";
      wifiItems +=   "<div class='wifi-name'>" + ss + "</div>";
      wifiItems +=   "<div class='wifi-signal sig-" + String(bars) + "'>";
      wifiItems +=     "<span></span><span></span><span></span><span></span>";
      wifiItems +=   "</div>";
      wifiItems += "</div>";
    }
  }

  String veh      = escapeHtml(extractJsonField(savedConfig, "veh"));
  String imei     = escapeHtml(extractJsonField(savedConfig, "imei"));
  String rtmp1    = escapeHtml(extractJsonField(savedConfig, "rtmp1"));
  String rtmp2    = escapeHtml(extractJsonField(savedConfig, "rtmp2"));
  String rtmp3    = escapeHtml(extractJsonField(savedConfig, "rtmp3"));
  String rtmp4    = escapeHtml(extractJsonField(savedConfig, "rtmp4"));
  String wifiPass = escapeHtml(extractJsonField(savedConfig, "wifi_pass"));

  String page =
    "<!doctype html><html lang='en'><head><meta name='viewport' content='width=device-width, initial-scale=1'>"
    "<title>PILAB GPS - Device Setup</title>"
    "<link href='https://fonts.googleapis.com/css2?family=Poppins:wght@300;400;600&display=swap' rel='stylesheet'>"
    "<style>"
      ":root{--ios-bg:#f2f2f7;--card-bg:#ffffff;--border:#d1d1d6;--label:#3a3a3c;"
      "--primary:#34c759;--input-bg:#ffffff;--placeholder:#9a9aa1;--toast-bg:#111827;}"
      "*{box-sizing:border-box;margin:0;padding:0;}"
      "body{font-family:'Poppins',-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;"
        "background:var(--ios-bg);color:#111827;}"
      ".wrap{display:flex;justify-content:center;padding:24px;min-height:100vh;}"
      ".card{background:var(--card-bg);border-radius:22px;padding:22px;max-width:520px;width:100%;"
        "box-shadow:0 18px 40px rgba(0,0,0,0.10);}"
      "h1{text-align:center;margin-bottom:8px;font-size:20px;font-weight:600;color:#111827;}"
      "label{display:block;margin-top:12px;font-weight:500;color:var(--label);font-size:13px;}"
      "input,textarea{width:100%;padding:11px 13px;margin-top:6px;border-radius:12px;border:1px solid var(--border);"
        "background:var(--input-bg);font-size:14px;}"
      "input::placeholder,textarea::placeholder{color:var(--placeholder);}"
      "input:focus,textarea:focus{border-color:var(--primary);outline:none;box-shadow:0 0 0 2px rgba(52,199,89,0.25);}"
      ".btn{width:100%;padding:14px;margin-top:22px;border:none;border-radius:16px;background:var(--primary);"
        "color:#fff;font-weight:600;font-size:15px;cursor:pointer;}"
      ".btn:active{transform:scale(0.98);}"
      "@media(max-width:520px){.card{padding:18px;border-radius:20px;}}"

      /* Wi-Fi dropdown */
      ".wifi-dropdown{position:relative;margin-top:6px;}"
      ".wifi-input{width:100%;padding:11px 13px;border-radius:12px;border:1px solid var(--border);"
        "background:var(--input-bg);padding-right:32px;font-size:14px;cursor:pointer;}"
      ".wifi-input::placeholder{color:var(--placeholder);}"
      ".wifi-input:focus{border-color:var(--primary);outline:none;box-shadow:0 0 0 2px rgba(52,199,89,0.25);}"
      ".wifi-dropdown::after{content:'\\25BE';position:absolute;right:12px;top:50%;transform:translateY(-50%);"
        "font-size:12px;color:#8e8e93;pointer-events:none;}"
      ".wifi-panel{position:absolute;left:0;right:0;top:100%;background:#fff;border-radius:16px;"
        "box-shadow:0 16px 36px rgba(0,0,0,0.16);max-height:260px;overflow-y:auto;margin-top:6px;"
        "display:none;z-index:20;border:1px solid #e5e5ea;}"
      ".wifi-panel.show{display:block;}"
      ".wifi-empty{padding:14px;font-size:13px;color:#8e8e93;text-align:center;}"
      ".wifi-item{padding:10px 14px;font-size:14px;border-bottom:1px solid #f2f2f7;cursor:pointer;"
        "display:flex;align-items:center;justify-content:space-between;}"
      ".wifi-item:last-child{border-bottom:none;}"
      ".wifi-item:hover{background:#f7f7fb;}"
      ".wifi-item-active{background:#e5f9ec;}"
      ".wifi-name{flex:1;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;padding-right:10px;}"
      ".wifi-signal{display:inline-block;width:20px;height:14px;position:relative;}"
      ".wifi-signal span{position:absolute;bottom:0;width:3px;border-radius:999px;background:#d1d1d6;}"
      ".wifi-signal span:nth-child(1){left:1px;height:4px;}"
      ".wifi-signal span:nth-child(2){left:6px;height:7px;}"
      ".wifi-signal span:nth-child(3){left:11px;height:10px;}"
      ".wifi-signal span:nth-child(4){left:16px;height:13px;}"
      ".sig-1 span:nth-child(1),"
      ".sig-2 span:nth-child(-n+2),"
      ".sig-3 span:nth-child(-n+3),"
      ".sig-4 span:nth-child(-n+4){background:#34c759;}"

      /* Saving overlay */
      ".overlay{position:fixed;inset:0;background:rgba(0,0,0,0.25);display:flex;align-items:center;"
        "justify-content:center;z-index:50;}"
      ".overlay.hidden{display:none;}"
      ".loader-box{background:#fff;padding:18px 22px;border-radius:18px;display:flex;flex-direction:column;"
        "align-items:center;gap:10px;box-shadow:0 14px 32px rgba(0,0,0,0.24);}"
      ".spinner{width:26px;height:26px;border-radius:50%;border:3px solid #e5e5ea;border-top-color:#34c759;"
        "animation:spin 0.8s linear infinite;}"
      ".loader-text{font-size:14px;color:#111827;}"
      "@keyframes spin{to{transform:rotate(360deg);}}"

      /* Toast */
      ".toast{position:fixed;left:50%;bottom:26px;transform:translateX(-50%);background:var(--toast-bg);"
        "color:#fff;padding:10px 16px;border-radius:18px;font-size:13px;opacity:0;pointer-events:none;"
        "transition:opacity 0.25s ease-out;z-index:60;}"
      ".toast.show{opacity:1;}"
    "</style></head><body>"
    "<div class='wrap'><div class='card'>"
    "<h1>PILAB GPS DEVICE SETUP</h1>"

    "<form id='cfgForm' method='POST' action='/save'>"
      "<label>Vehicle Number *</label>"
      "<input type='text' name='veh' placeholder='KA-05-1234' value='" + veh + "'>"

      "<label>RTMP URL 1 *</label>"
      "<input type='text' name='rtmp1' placeholder='rtmp://server/live/stream1' value='" + rtmp1 + "'>"

      "<label>RTMP URL 2 *</label>"
      "<input type='text' name='rtmp2' placeholder='rtmp://server/live/stream2' value='" + rtmp2 + "'>"

      "<label>RTMP URL 3</label>"
      "<input type='text' name='rtmp3' placeholder='Optional' value='" + rtmp3 + "'>"

      "<label>RTMP URL 4</label>"
      "<input type='text' name='rtmp4' placeholder='Optional' value='" + rtmp4 + "'>"

      "<label>IMEI Number *</label>"
      "<input type='text' name='imei' placeholder='IMEI123456789' value='" + imei + "'>"

      "<label>Select WiFi *</label>"
      "<div id='wifi_dropdown' class='wifi-dropdown'>"
        "<input id='wifi_input' class='wifi-input' type='text' "
           "placeholder='-- Select WiFi --' value='" + selectedWifi + "' readonly>"
        "<input id='wifi_ssid' type='hidden' name='wifi_ssid' value='" + selectedWifi + "'>"
        "<div id='wifi_panel' class='wifi-panel'>" + wifiItems + "</div>"
      "</div>"

      "<label>WiFi Password *</label>"
      "<input type='password' name='wifi_pass' placeholder='WiFi Password' value='" + wifiPass + "'>"

      "<button class='btn' type='submit'>Save & Restart Device</button>"
    "</form>"

    "</div></div>"

    "<div id='saving_overlay' class='overlay hidden'>"
      "<div class='loader-box'>"
        "<div class='spinner'></div>"
        "<div class='loader-text'>Saving configuration...</div>"
      "</div>"
    "</div>"

    "<div id='toast' class='toast'>Saved. Device restarting...</div>"

    "<script>"
      "document.addEventListener('DOMContentLoaded',function(){"
        // WiFi dropdown JS
        "var input=document.getElementById('wifi_input');"
        "var hidden=document.getElementById('wifi_ssid');"
        "var panel=document.getElementById('wifi_panel');"

        "if(input){"
          "input.addEventListener('click',function(e){"
            "e.stopPropagation();"
            "panel.classList.toggle('show');"
          "});"
        "}"

        "panel.querySelectorAll('.wifi-item').forEach(function(el){"
          "el.addEventListener('click',function(){"
            "var ssid=this.getAttribute('data-ssid');"
            "input.value=ssid;"
            "hidden.value=ssid;"
            "panel.classList.remove('show');"
          "});"
        "});"

        "document.addEventListener('click',function(){"
          "panel.classList.remove('show');"
        "});"

        // AJAX save with overlay + toast
        "var form=document.getElementById('cfgForm');"
        "var overlay=document.getElementById('saving_overlay');"
        "var toast=document.getElementById('toast');"

        "form.addEventListener('submit',function(e){"
          "e.preventDefault();"
          "overlay.classList.remove('hidden');"
          "var data=new FormData(form);"
          "fetch('/save',{method:'POST',body:data})"
            ".then(function(r){return r.text();})"
            ".then(function(){"
              "overlay.classList.add('hidden');"
              "toast.textContent='Saved. Device restarting...';"
              "toast.classList.add('show');"
              "setTimeout(function(){toast.classList.remove('show');},2500);"
            "})"
            ".catch(function(){"
              "overlay.classList.add('hidden');"
              "toast.textContent='Failed to save. Please try again.';"
              "toast.classList.add('show');"
              "setTimeout(function(){toast.classList.remove('show');},3000);"
            "});"
        "});"
      "});"
    "</script>"

    "</body></html>";

  return page;
}

/* ================== HTTP Handlers ================== */

// simple helper: is host header an IP?
bool isIpHost(const String &host) {
  IPAddress ip;
  return ip.fromString(host);
}

void handleRoot() {
  // For captive portal: if user asked for some domain (not IP), redirect to our IP
  String host = server.hostHeader();
  if (!isIpHost(host) && host != String("192.168.4.1")) {
    IPAddress ip = WiFi.softAPIP();
    String url = "http://" + ip.toString();
    server.sendHeader("Location", url, true);
    server.send(302, "text/plain", "");
    return;
  }

  String page = makeSetupPage();
  server.send(200, "text/html", page);
}

void handleSave() {
  Serial.println("[WEB] /save called");
  if (!server.hasArg("veh") || !server.hasArg("rtmp1") || !server.hasArg("rtmp2")
      || !server.hasArg("imei") || !server.hasArg("wifi_ssid") || !server.hasArg("wifi_pass")) {
    Serial.println("[WEB] Missing required fields!");
    server.send(400, "application/json", "{\"status\":\"error\",\"msg\":\"Missing fields\"}");
    return;
  }

  String j = "{";
  j += "\"veh\":\""       + escapeJson(server.arg("veh"))       + "\",";
  j += "\"imei\":\""      + escapeJson(server.arg("imei"))      + "\",";
  j += "\"rtmp1\":\""     + escapeJson(server.arg("rtmp1"))     + "\",";
  j += "\"rtmp2\":\""     + escapeJson(server.arg("rtmp2"))     + "\",";
  j += "\"rtmp3\":\""     + escapeJson(server.arg("rtmp3"))     + "\",";
  j += "\"rtmp4\":\""     + escapeJson(server.arg("rtmp4"))     + "\",";
  j += "\"wifi_ssid\":\"" + escapeJson(server.arg("wifi_ssid")) + "\",";
  j += "\"wifi_pass\":\"" + escapeJson(server.arg("wifi_pass")) + "\"";
  j += "}";

  bool ok = saveConfig(j);
  if (ok) {
    server.send(200, "application/json", "{\"status\":\"ok\"}");
    Serial.println("[WEB] Config saved. Restarting...");
    delay(1300);
    ESP.restart();
  } else {
    server.send(500, "application/json", "{\"status\":\"error\",\"msg\":\"save failed\"}");
  }
}

/* ================== AP + Captive Portal helper ================== */

void startAccessPointWithCaptive() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP("PILAB-GPS", "pilab123");
  IPAddress apIP = WiFi.softAPIP();
  Serial.print("[AP] AP started. IP = ");
  Serial.println(apIP);

  dnsServer.start(DNS_PORT, "*", apIP);  // all domains -> our IP
  Serial.println("[DNS] Captive portal DNS started");
}

/* ================== Setup & Loop ================== */

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("\n=== PILAB GPS DEVICE BOOT ===");

  pinMode(FORMAT_BUTTON, INPUT_PULLUP);

  EEPROM.begin(EEPROM_SIZE);
  hasData = loadConfig();

  if (!hasData) {
    Serial.println("[MODE] No config found - starting AP (setup mode) ...");
    startAccessPointWithCaptive();
  } else {
    Serial.println("[MODE] Config present - attempting to connect to saved WiFi ...");
    String ssid = extractJsonField(savedConfig, "wifi_ssid");
    String pass = extractJsonField(savedConfig, "wifi_pass");
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());

    int tries = 0;
    while (WiFi.status() != WL_CONNECTED && tries < 20) {
      Serial.print(".");
      delay(500);
      tries++;
      server.handleClient();
      checkButton();
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("[WIFI] Connected. IP: ");
      Serial.println(WiFi.localIP());
      // in STA mode we don't run DNS captive portal
    } else {
      Serial.println("[WIFI] Failed to connect - falling back to AP mode");
      startAccessPointWithCaptive();
    }
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);  // any path -> captive portal page

  server.begin();
  Serial.println("[WEB] HTTP server started on port 80");
}

void loop() {
  dnsServer.processNextRequest();  // handle captive portal DNS (no effect if not started)
  server.handleClient();
  checkButton();
}
