#include "provision.h"
#include "unit_common.h"
#include "mqtt_v2.h"

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
ProvConfig g_prov;
ProvState g_prov_state = PROV_BOOT;
IPAddress g_ap_ip(192, 168, 4, 1);
IPAddress g_sta_ip(0, 0, 0, 0);
WebServer g_prov_server(80);

// ---------------------------------------------------------------------------
// NVS helpers
// ---------------------------------------------------------------------------
static void prov_nvs_save() {
  Preferences prefs;
  if (!prefs.begin("cxprov", false)) return;
  prefs.putBool("configured", g_prov.configured);
  prefs.putString("wifi_ssid", g_prov.wifi_ssid);
  prefs.putString("wifi_pass", g_prov.wifi_pass);
  prefs.putString("mqtt_host", g_prov.mqtt_host);
  prefs.putUInt("mqtt_port", g_prov.mqtt_port);
  prefs.putString("http_host", g_prov.http_host);
  prefs.putUInt("http_port", g_prov.http_port);
  prefs.putString("device_code", g_prov.device_code);
  prefs.putString("node_code", g_prov.node_code);
  prefs.end();
}

static void prov_nvs_load() {
  Preferences prefs;
  if (!prefs.begin("cxprov", true)) return;
  g_prov.configured = prefs.getBool("configured", false);
  if (g_prov.configured) {
    strncpy(g_prov.wifi_ssid, prefs.getString("wifi_ssid", "").c_str(), sizeof(g_prov.wifi_ssid) - 1);
    strncpy(g_prov.wifi_pass, prefs.getString("wifi_pass", "").c_str(), sizeof(g_prov.wifi_pass) - 1);
    strncpy(g_prov.mqtt_host, prefs.getString("mqtt_host", "127.0.0.1").c_str(), sizeof(g_prov.mqtt_host) - 1);
    g_prov.mqtt_port = prefs.getUInt("mqtt_port", 1883);
    strncpy(g_prov.http_host, prefs.getString("http_host", "127.0.0.1").c_str(), sizeof(g_prov.http_host) - 1);
    g_prov.http_port = prefs.getUInt("http_port", 3000);
    strncpy(g_prov.device_code, prefs.getString("device_code", "esp32-lab-03").c_str(), sizeof(g_prov.device_code) - 1);
    strncpy(g_prov.node_code, prefs.getString("node_code", "node-lab-03").c_str(), sizeof(g_prov.node_code) - 1);
  }
  prefs.end();

  // Mirror into unit_common globals
  strncpy(g_device_code, g_prov.device_code, sizeof(g_device_code) - 1);
  strncpy(g_node_code, g_prov.node_code, sizeof(g_node_code) - 1);
}

// ---------------------------------------------------------------------------
// Web UI (served from PROGMEM, no SPIFFS dependency)
// ---------------------------------------------------------------------------
const char PROV_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html><head><meta name="viewport" content="width=device-width, initial-scale=1"><title>CampusX Setup</title>
<style>body{font-family:sans-serif;max-width:480px;margin:2em auto;padding:1em;background:#0b0c10;color:#c0c0ff;}
input,select{width:100%;padding:0.6em;margin:0.5em 0;border:1px solid #444;border-radius:4px;background:#1a1b26;color:#fff;}
button{width:100%;padding:0.8em;background:#1e3a8a;color:#fff;border:none;border-radius:4px;font-weight:bold;}
label{display:block;margin-top:1em;font-size:0.9em;color:#88a;}
h1{color:#4fc3f7;} p{color:#aaa;font-size:0.9em;}
</style></head><body>
<h1>CampusX Node Setup</h1>
<p>Configure Wi-Fi and backend for <b>esp32-lab-03</b> telemetry unit tests.</p>
<form action="/save" method="post">
<label>Wi-Fi SSID</label><input name="ssid" placeholder="SSID" required>
<label>Wi-Fi Password</label><input name="pass" type="password" placeholder="Password">
<label>MQTT Host</label><input name="mhost" value="127.0.0.1">
<label>MQTT Port</label><input name="mport" type="number" value="1883">
<label>Device Code</label><input name="dcode" value="esp32-lab-03">
<label>Node Code</label><input name="ncode" value="node-lab-03">
<button type="save">Save & Reboot</button>
</form>
<p><a href="/status">Connection status</a></p>
</body></html>
)rawliteral";

static void prov_handle_root() {
  g_prov_server.send(200, "text/html", FPSTR(PROV_HTML));
}

static void prov_handle_save() {
  String ssid = g_prov_server.arg("ssid");
  String pass = g_prov_server.arg("pass");
  String mhost = g_prov_server.arg("mhost");
  String mport = g_prov_server.arg("mport");
  String dcode = g_prov_server.arg("dcode");
  String ncode = g_prov_server.arg("ncode");

  strncpy(g_prov.wifi_ssid, ssid.c_str(), sizeof(g_prov.wifi_ssid) - 1);
  strncpy(g_prov.wifi_pass, pass.c_str(), sizeof(g_prov.wifi_pass) - 1);
  strncpy(g_prov.mqtt_host, mhost.c_str(), sizeof(g_prov.mqtt_host) - 1);
  g_prov.mqtt_port = (uint16_t)mport.toInt();
  if (g_prov.mqtt_port == 0) g_prov.mqtt_port = 1883;
  strncpy(g_prov.device_code, dcode.c_str(), sizeof(g_prov.device_code) - 1);
  strncpy(g_prov.node_code, ncode.c_str(), sizeof(g_prov.node_code) - 1);
  g_prov.configured = true;

  prov_nvs_save();

  // Mirror into unit_common
  strncpy(g_device_code, g_prov.device_code, sizeof(g_device_code) - 1);
  strncpy(g_node_code, g_prov.node_code, sizeof(g_node_code) - 1);

  g_prov_server.send(200, "text/html",
    "<html><body><h2>Saved.</h2><p>Rebooting to apply configuration...</p>"
    "<script>setTimeout(()=>location.reload(),1500);</script></body></html>");
  delay(500);
  ESP.restart();
}

static void prov_handle_status() {
  char json[256];
  snprintf(json, sizeof(json),
    "{\"configured\":%s,\"wifi_connected\":%s,\"sta_ip\":\"%s\",\"ap_ip\":\"%s\",\"mqtt_host\":\"%s:%u\",\"device_code\":\"%s\"}",
    g_prov.configured ? "true" : "false",
    (WiFi.status() == WL_CONNECTED) ? "true" : "false",
    WiFi.localIP().toString().c_str(),
    g_ap_ip.toString().c_str(),
    g_prov.mqtt_host, g_prov.mqtt_port,
    g_prov.device_code);
  g_prov_server.send(200, "application/json", json);
}

static void prov_web_setup() {
  g_prov_server.on("/", HTTP_GET, prov_handle_root);
  g_prov_server.on("/save", HTTP_POST, prov_handle_save);
  g_prov_server.on("/status", HTTP_GET, prov_handle_status);
  g_prov_server.begin();
}

// ---------------------------------------------------------------------------
// State machine
// ---------------------------------------------------------------------------
static uint32_t g_sta_connect_start = 0;
static bool g_web_started = false;

void prov_begin() {
  prov_nvs_load();

  if (!g_prov.configured) {
    Serial.println("[PROV] Not configured — starting SoftAP");
    g_prov_state = PROV_AP_MODE;
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(g_ap_ip, g_ap_ip, IPAddress(255, 255, 255, 0));
    char ap_ssid[32];
    snprintf(ap_ssid, sizeof(ap_ssid), "CampusX-Setup-%06X", (uint32_t)ESP.getEfuseMac());
    WiFi.softAP(ap_ssid);
    prov_web_setup();
    g_web_started = true;
    Serial.print("[PROV] AP SSID: "); Serial.println(ap_ssid);
    Serial.print("[PROV] AP IP: "); Serial.println(WiFi.softAPIP().toString());
    return;
  }

  Serial.println("[PROV] Configured — attempting STA connection");
  g_prov_state = PROV_STA_CONNECTING;
  WiFi.mode(WIFI_STA);
  WiFi.begin(g_prov.wifi_ssid, g_prov.wifi_pass);
  g_sta_connect_start = millis();
}

void prov_run() {
  switch (g_prov_state) {
    case PROV_AP_MODE:
      g_prov_server.handleClient();
      break;

    case PROV_STA_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) {
        g_sta_ip = WiFi.localIP();
        g_prov_state = PROV_STA_CONNECTED;
        Serial.println("[PROV] Wi-Fi connected");
        Serial.print("[PROV] STA IP: "); Serial.println(g_sta_ip.toString());
      } else if (millis() - g_sta_connect_start > 10000) {
        Serial.println("[PROV] STA timeout — falling back to AP_MODE");
        g_prov_state = PROV_AP_MODE;
        WiFi.mode(WIFI_AP);
        WiFi.softAPConfig(g_ap_ip, g_ap_ip, IPAddress(255, 255, 255, 0));
        char ap_ssid[32];
        snprintf(ap_ssid, sizeof(ap_ssid), "CampusX-Setup-%06X", (uint32_t)ESP.getEfuseMac());
        WiFi.softAP(ap_ssid);
        if (!g_web_started) { prov_web_setup(); g_web_started = true; }
        Serial.print("[PROV] AP SSID: "); Serial.println(ap_ssid);
        Serial.print("[PROV] AP IP: "); Serial.println(WiFi.softAPIP().toString());
      }
      break;

    case PROV_STA_CONNECTED:
      g_prov_state = PROV_MQTT_CONNECT;
      break;

    case PROV_MQTT_CONNECT:
      // Handled by mqtt_v2::run(); transition to RUN when connected
      if (g_mqtt.connected()) {
        g_prov_state = PROV_RUN;
        Serial.println("[PROV] MQTT connected — RUN state");
      }
      break;

    case PROV_RUN:
      // Nothing to do here; MQTT reconnection handled by mqtt_v2::run()
      if (!g_mqtt.connected()) {
        g_prov_state = PROV_MQTT_CONNECT;
      }
      break;

    default:
      break;
  }
}

bool prov_is_configured() { return g_prov.configured; }
bool prov_wifi_connected() { return WiFi.status() == WL_CONNECTED; }
const char* prov_get_mqtt_host() { return g_prov.mqtt_host; }
uint16_t prov_get_mqtt_port() { return g_prov.mqtt_port; }
const char* prov_get_device_code() { return g_prov.device_code; }
const char* prov_get_node_code() { return g_prov.node_code; }

void prov_reset() {
  Preferences prefs;
  if (!prefs.begin("cxprov", false)) return;
  prefs.clear();
  prefs.end();
  ESP.restart();
}
