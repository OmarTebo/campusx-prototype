// main.cpp — head_counter Eye: dumb JPEG streamer, Brain (PC) does all AI.
// Target: Hiwonder ESP32-S3 CAM (carrier v1.0, CH340 USB-C) + GC2145 TY-G2145-21MM (no HW JPEG).
// Pins: CAMERA_MODEL_HIWONDER_S3 (== ESP32S3_EYE, from Hiwonder FaceDetection source).
// Flow: sensor RGB565 in DRAM -> frame2jpg_cb() chunks -> HTTP.
// Endpoints:
//   GET /          — status page + inline photo
//   GET /jpg       — single JPEG from 4Hz buffer (PC polls this @1Hz-4Hz)
//   GET /stream    — MJPEG browser debug (~5FPS, 5min auto-break)
//   GET /tune      — live sensor tune: ?b=..&c=..&s=..&ae=..&agc=..&wb=..&vf=..&hm=
//   GET /health    — JSON: ip, rssi, uptime_s, free_heap, psram, wifi mode
//   GET /wifi-config — captive portal WiFi config form (GET)
//   POST /wifi-config — save SSID+Pass to NVS, restart (POST)
//   POST /wifi-reset   — clear NVS credentials, restart into AP-only mode
// WiFi: WIFI_AP_STA (AP always on at 192.168.4.1 + STA to saved credentials).
// Credentials stored in NVS namespace "wifi_config" (keys: ssid, pass).
// Frame buffer: 4Hz background capture into static JPEG scratch; /jpg serves buffer instantly.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "esp_camera.h"
#include "esp_log.h"
#include "camera_pins.h"

// mDNS hostname — the camera advertises itself as esp-counter.local on the LAN.
// This lets any device on the same network (PC, phone, Docker host) reach it
// without knowing the DHCP-assigned IP.
static const char* MDNS_HOSTNAME = "esp-counter";
static const char* MDNS_SERVICE = "_http._tcp";
static const uint16_t MDNS_PORT = 80;

static WebServer server(80);
static DNSServer dnsServer;
static Preferences prefs;

// ------------------------------------------------------------------
// Access Point (always on) — used for initial config and re-config.
// ------------------------------------------------------------------
static const char* AP_SSID_PREFIX = "ESP_CAM_";
static const char* AP_PASSWORD = "esp12345";
static IPAddress AP_IP(192, 168, 4, 1);
static IPAddress AP_GW(192, 168, 4, 1);
static IPAddress AP_SN(255, 255, 255, 0);
static const char* DNS_CAPTIVE_REDIRECT = "192.168.4.1";

// ------------------------------------------------------------------
// NVS (Preferences) keys for WiFi + CV server push configuration.
// ------------------------------------------------------------------
static const char* NVS_NAMESPACE = "wifi_config";
static const char* NVS_KEY_SSID = "ssid";
static const char* NVS_KEY_PASS = "pass";
static const char* NVS_KEY_SRV_HOST = "srv_host";
static const char* NVS_KEY_SRV_PORT = "srv_port";

static String s_srv_host = "";
static uint16_t s_srv_port = 5000;
static WiFiClient s_push_client;
static unsigned long s_last_push = 0;
static const unsigned long PUSH_INTERVAL_MS = 500; // 2 Hz outbound push to /ingest
static uint32_t s_push_ok_count = 0;
static bool s_last_push_ok = false;

// ------------------------------------------------------------------
// Frame buffer for 2Hz streaming (PSRAM-first, safe DRAM fallback).
// ------------------------------------------------------------------
static framesize_t BOOT_FRAMESIZE = FRAMESIZE_240X240;
static uint8_t* s_jpg_buf = nullptr;
static size_t s_jpg_buf_size = 0;
static uint8_t s_jpg_quality = 50;
static size_t s_jpg_len = 0;
static volatile bool s_jpg_ready = false;
static unsigned long s_last_capture = 0;
static const unsigned long CAPTURE_INTERVAL_MS = 500; // 2 Hz (matches PUSH_INTERVAL_MS)
static bool s_ap_active = false;
static bool s_has_saved_creds = false;

// ------------------------------------------------------------------
// Camera + JPEG helpers.
// ------------------------------------------------------------------

static size_t jpg_chunk_cb(void* /*arg*/, size_t index, const void* data, size_t len) {
  if (!s_jpg_buf || index + len > s_jpg_buf_size) return 0;
  memcpy(s_jpg_buf + index, data, len);
  s_jpg_len = index + len;
  return len;
}

static bool captureJpegToBuffer() {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("[eye] fb_get NULL");
    return false;
  }
  const int fbWidth = fb->width;
  const int fbHeight = fb->height;
  const pixformat_t fbFormat = fb->format;
  s_jpg_len = 0;
  bool ok = frame2jpg_cb(fb, s_jpg_quality, jpg_chunk_cb, nullptr);
  esp_camera_fb_return(fb);
  s_jpg_ready = ok && s_jpg_len > 0;
  if (!s_jpg_ready) {
    Serial.printf("[eye] frame2jpg_cb fail fb=%dx%d fmt=%d heap=%u\n",
                  fbWidth, fbHeight, fbFormat, (unsigned)ESP.getFreeHeap());
  }
  return s_jpg_ready;
}

static void backgroundCapture() {
  unsigned long now = millis();
  if (now - s_last_capture >= CAPTURE_INTERVAL_MS) {
    s_last_capture = now;
    captureJpegToBuffer();
  }
}

static bool pushJpegToServer() {
  if (!s_jpg_ready || s_jpg_len == 0 || s_srv_host.length() == 0 || s_srv_port == 0) return false;
  if (WiFi.status() != WL_CONNECTED) return false;

  s_push_client.setTimeout(1500);
  if (!s_push_client.connect(s_srv_host.c_str(), s_srv_port, 1500)) {
    s_last_push_ok = false;
    return false;
  }

  char hdr[192];
  int hlen = snprintf(hdr, sizeof(hdr),
    "POST /ingest HTTP/1.1\r\n"
    "Host: %s:%u\r\n"
    "Content-Type: image/jpeg\r\n"
    "Content-Length: %u\r\n"
    "Connection: close\r\n\r\n",
    s_srv_host.c_str(), (unsigned)s_srv_port, (unsigned)s_jpg_len);
  if (hlen <= 0 || (size_t)hlen >= sizeof(hdr)) {
    s_push_client.stop();
    s_last_push_ok = false;
    return false;
  }

  if (s_push_client.write((const uint8_t*)hdr, (size_t)hlen) != (size_t)hlen ||
      s_push_client.write(s_jpg_buf, s_jpg_len) != s_jpg_len) {
    s_push_client.stop();
    s_last_push_ok = false;
    return false;
  }

  unsigned long t0 = millis();
  while (s_push_client.connected() && !s_push_client.available() && millis() - t0 < 1500) {
    delay(2);
  }
  String statusLine = s_push_client.available() ? s_push_client.readStringUntil('\n') : "";
  s_push_client.stop();

  s_last_push_ok = (statusLine.indexOf("200") >= 0);
  if (s_last_push_ok) s_push_ok_count++;
  return s_last_push_ok;
}

static void backgroundPush() {
  if (s_srv_host.length() == 0 || s_srv_port == 0 || WiFi.status() != WL_CONNECTED) return;
  unsigned long now = millis();
  if (now - s_last_push >= PUSH_INTERVAL_MS) {
    s_last_push = now;
    pushJpegToServer();
  }
}

static bool initCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  const bool hasPsram = psramFound();
  // Suppress cam_hal/camera ESP_LOG* calls: prebuilt IDF cam_task has a 2KB stack and
  // vprintf() inside __wrap_esp_log_write overflows its stack canary on any log line.
  esp_log_level_set("cam_hal", ESP_LOG_NONE);
  esp_log_level_set("camera", ESP_LOG_NONE);
  config.xclk_freq_hz = hasPsram ? 10000000 : XCLK_FREQ_HZ;
  // GC2145 has no JPEG encoder: capture RGB565, encode to JPEG per-request via frame2jpg().
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = BOOT_FRAMESIZE;
  config.jpeg_quality = 12;  // unused for RGB565, kept for API compat
  config.fb_count = hasPsram ? 2 : 1;
  config.fb_location = hasPsram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  config.grab_mode = hasPsram ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[eye] camera init failed 0x%x (check pins/sensor/PSRAM)\n", err);
    return false;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s) {
    Serial.printf("[eye] sensor PID=0x%04x (expect 0x2145 GC2145)\n", s->id.PID);
    s->set_brightness(s, 0);
    s->set_contrast(s, 0);
    s->set_saturation(s, -1);
    s->set_gain_ctrl(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_awb_gain(s, 1);
    s->set_ae_level(s, 1);
    s->set_aec_value(s, 300);
  }
  Serial.printf("[eye] camera init OK (RGB565, soft-JPEG, 2Hz buffer, fb=%s)\n",
                hasPsram ? "PSRAMx2" : "DRAMx1");
  return true;
}

// ------------------------------------------------------------------
// NVS WiFi credential helpers.
// ------------------------------------------------------------------

static bool readWifiCredentials(String& ssid, String& pass, String& srvHost, uint16_t& srvPort) {
  if (!prefs.begin(NVS_NAMESPACE, false)) return false;
  ssid = prefs.getString(NVS_KEY_SSID, "");
  pass = prefs.getString(NVS_KEY_PASS, "");
  srvHost = prefs.getString(NVS_KEY_SRV_HOST, "");
  srvPort = prefs.getUShort(NVS_KEY_SRV_PORT, 5000);
  if (srvPort == 0) srvPort = 5000;
  prefs.end();
  return (ssid.length() > 0);
}

static bool writeWifiCredentials(const String& ssid, const String& pass, const String& srvHost, uint16_t srvPort) {
  if (!prefs.begin(NVS_NAMESPACE, false)) return false;
  prefs.putString(NVS_KEY_SSID, ssid);
  prefs.putString(NVS_KEY_PASS, pass);
  prefs.putString(NVS_KEY_SRV_HOST, srvHost);
  prefs.putUShort(NVS_KEY_SRV_PORT, srvPort ? srvPort : 5000);
  prefs.end();
  return true;
}

static bool clearWifiCredentials() {
  if (!prefs.begin(NVS_NAMESPACE, false)) return false;
  prefs.remove(NVS_KEY_SSID);
  prefs.remove(NVS_KEY_PASS);
  prefs.remove(NVS_KEY_SRV_HOST);
  prefs.remove(NVS_KEY_SRV_PORT);
  prefs.end();
  return true;
}

// ------------------------------------------------------------------
// WiFi setup: AP always on + STA to saved credentials.
// ------------------------------------------------------------------

static String buildApSsid() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[32];
  snprintf(buf, sizeof(buf), "%s%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
  return String(buf);
}

static void startAp() {
  String apSsid = buildApSsid();
  WiFi.softAPConfig(AP_IP, AP_GW, AP_SN);
  WiFi.softAP(apSsid.c_str(), AP_PASSWORD);
  Serial.printf("[eye] AP started: ssid=%s ip=%s\n", apSsid.c_str(), WiFi.softAPIP().toString().c_str());
}

static void startMdns() {
  if (!MDNS.begin(MDNS_HOSTNAME)) {
    Serial.println("[eye] mDNS responder failed to start");
  } else {
    MDNS.addService(MDNS_SERVICE, "tcp", MDNS_PORT);
    Serial.printf("[eye] mDNS responder active: http://%s.local\n", MDNS_HOSTNAME);
  }
}

static bool startSta(const String& ssid, const String& pass) {
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("[eye] STA connecting to %s...", ssid.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[eye] STA OK ip=%s rssi=%d hostname=%s\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI(), WiFi.getHostname());
    return true;
  }
  Serial.println("[eye] STA FAILED (will start fallback AP + retry in loop)");
  return false;
}

// ------------------------------------------------------------------
// HTTP handlers.
// ------------------------------------------------------------------

static void handleRoot() {
  String apSsid = buildApSsid();
  String staIp = WiFi.localIP().toString();
  bool staConnected = (WiFi.status() == WL_CONNECTED);
  char html[1024];
  snprintf(html, sizeof(html),
    "<html><head><title>esp-counter Eye</title><meta name='viewport' content='width=device-width,initial-scale=1'></head><body>"
    "<h1>esp-counter Eye (Hiwonder ESP32-S3 + GC2145)</h1>"
    "<p>AP: %s | STA: %s %s</p>"
    "<p>uptime=%lus free=%u psram=%u</p>"
    "<ul>"
    "<li><a href='/jpg'>/jpg</a> single JPEG from 2Hz buffer</li>"
    "<li><a href='/stream'>/stream</a> MJPEG debug (~5FPS)</li>"
    "<li><a href='/tune'>/tune</a> live sensor tune</li>"
    "<li><a href='/health'>/health</a> JSON status</li>"
    "<li><a href='/wifi-config'>/wifi-config</a> configure WiFi</li>"
    "</ul>"
    "<img src='/jpg' width='320'/>"
    "</body></html>",
    s_ap_active ? (apSsid + " (192.168.4.1)").c_str() : "off (STA-only)",
    staIp.c_str(),
    staConnected ? "(connected)" : "(not connected)",
    (unsigned long)(millis() / 1000),
    (unsigned)ESP.getFreeHeap(),
    (unsigned)ESP.getPsramSize());
  server.send(200, "text/html", html);
}

static void handleJpg() {
  // Serve the buffered 4Hz JPEG instantly (no on-demand capture delay).
  if (!s_jpg_ready || s_jpg_len == 0) {
    // Fallback: capture once if buffer not ready yet.
    captureJpegToBuffer();
    if (!s_jpg_ready) {
      server.send(503, "text/plain", "capture failed");
      return;
    }
  }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send_P(200, "image/jpeg", (const char*)s_jpg_buf, s_jpg_len);
}

static void handleTune() {
  sensor_t* s = esp_camera_sensor_get();
  if (!s) { server.send(503, "text/plain", "no sensor"); return; }
  if (server.hasArg("b")) s->set_brightness(s, constrain(server.arg("b").toInt(), -2, 2));
  if (server.hasArg("c")) s->set_contrast(s, constrain(server.arg("c").toInt(), -2, 2));
  if (server.hasArg("s")) s->set_saturation(s, constrain(server.arg("s").toInt(), -2, 2));
  if (server.hasArg("ae")) s->set_ae_level(s, constrain(server.arg("ae").toInt(), -2, 2));
  if (server.hasArg("agc")) s->set_gainceiling(s, (gainceiling_t)constrain(server.arg("agc").toInt(), 0, 6));
  if (server.hasArg("aecv")) s->set_aec_value(s, constrain(server.arg("aecv").toInt(), 0, 1200));
  if (server.hasArg("wb")) s->set_awb_gain(s, constrain(server.arg("wb").toInt(), 0, 1));
  if (server.hasArg("vf")) s->set_vflip(s, constrain(server.arg("vf").toInt(), 0, 1));
  if (server.hasArg("hm")) s->set_hmirror(s, constrain(server.arg("hm").toInt(), 0, 1));
  server.send(200, "application/json", "{\"ok\":true,\"hint\":\"GET /jpg to see effect\"}");
}

static void handleHealth() {
  String apSsid = buildApSsid();
  String staIp = WiFi.localIP().toString();
  bool staConnected = (WiFi.status() == WL_CONNECTED);
  char js[576];
  snprintf(js, sizeof(js),
    "{\"ok\":true,\"hostname\":\"%s\",\"mdns\":\"%s.local\",\"ap_active\":%s,\"ap_ssid\":\"%s\",\"ap_ip\":\"192.168.4.1\","
    "\"sta_ip\":\"%s\",\"sta_connected\":%s,\"rssi\":%d,\"uptime_s\":%lu,"
    "\"free_heap\":%u,\"psram\":%u,\"jpg_ready\":%s,\"jpg_len\":%u,"
    "\"server_host\":\"%s\",\"server_port\":%u,\"push_ok\":%s,\"push_count\":%lu}",
    MDNS_HOSTNAME, MDNS_HOSTNAME,
    s_ap_active ? "true" : "false",
    apSsid.c_str(),
    staIp.c_str(),
    staConnected ? "true" : "false",
    WiFi.RSSI(),
    (unsigned long)(millis() / 1000),
    (unsigned)ESP.getFreeHeap(),
    (unsigned)ESP.getPsramSize(),
    s_jpg_ready ? "true" : "false",
    (unsigned)s_jpg_len,
    s_srv_host.c_str(),
    (unsigned)s_srv_port,
    s_last_push_ok ? "true" : "false",
    (unsigned long)s_push_ok_count);
  server.send(200, "application/json", js);
}

static void handleStream() {
  WiFiClient client = server.client();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  String head = String("HTTP/1.1 200 OK\r\nContent-Type: ") + "multipart/x-mixed-replace;boundary=frame" +
              "\r\nAccess-Control-Allow-Origin: *\r\n\r\n";
  client.print(head);
  uint32_t frames = 0; uint32_t t0 = millis();
  while (client.connected()) {
    backgroundCapture(); // keep buffer fresh
    if (!s_jpg_ready) { delay(50); continue; }
    client.printf("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)s_jpg_len);
    client.write(s_jpg_buf, s_jpg_len);
    client.print("\r\n");
    frames++;
    delay(200); // ~5 FPS cap
    if (millis() - t0 > 300000UL) break;
  }
}

// Captive portal: serve the WiFi + CV server config form for any host in AP mode.
static void handleWifiConfigGet() {
  String apSsid = buildApSsid();
  bool haveCreds;
  String ssid, pass, srvHost;
  uint16_t srvPort = 5000;
  haveCreds = readWifiCredentials(ssid, pass, srvHost, srvPort);
  char html[2560];
  snprintf(html, sizeof(html),
    "<html><head><title>ESP-CAM Setup</title>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<style>body{font-family:sans-serif;max-width:400px;margin:40px auto;padding:0 16px}"
    "input{width:100%;padding:8px;margin:8px 0;border:1px solid #ccc;border-radius:4px}"
    "button{width:100%;padding:10px;background:#0066cc;color:#fff;border:none;border-radius:4px;cursor:pointer}"
    "button:hover{background:#0055aa}.note{font-size:0.9em;color:#666;margin-top:16px}</style>"
    "</head><body>"
    "<h1>ESP-CAM Setup</h1>"
    "<p>Connect your phone/PC to AP <b>%s</b>, then enter WiFi &amp; CV Server details.</p>"
    "<form method='POST' action='/wifi-config'>"
    "<label>WiFi SSID</label>"
    "<input name='ssid' placeholder='Your WiFi SSID' value='%s' required>"
    "<label>WiFi Password</label>"
    "<input name='pass' type='password' placeholder='Leave blank to keep existing'>"
    "<label>CV Server IP / Host (optional push target)</label>"
    "<input name='srv_host' placeholder='e.g. 192.168.100.115' value='%s'>"
    "<label>CV Server Port</label>"
    "<input name='srv_port' type='number' min='1' max='65535' value='%u'>"
    "<button type='submit'>Save &amp; Connect</button>"
    "</form>"
    "<p class='note'>Credentials &amp; server target are saved to NVS and restored on every reset.</p>"
    "<form method='POST' action='/wifi-reset' style='margin-top:12px'>"
    "<button type='submit' style='background:#b91c1c'>Clear saved WiFi &amp; restart</button>"
    "</form>"
    "<img src='/jpg' width='240' style='margin-top:16px;border:1px solid #ccc'/>"
    "</body></html>",
    apSsid.c_str(),
    haveCreds ? ssid.c_str() : "",
    srvHost.c_str(),
    (unsigned)srvPort);
  server.send(200, "text/html", html);
}

static void handleWifiConfigPost() {
  if (!server.hasArg("ssid")) {
    server.send(400, "text/plain", "Missing ssid parameter");
    return;
  }
  String oldSsid, oldPass, oldHost;
  uint16_t oldPort = 5000;
  readWifiCredentials(oldSsid, oldPass, oldHost, oldPort);

  String ssid = server.arg("ssid");
  ssid.trim();
  String pass = server.hasArg("pass") ? server.arg("pass") : "";
  if (pass.length() == 0 && ssid == oldSsid) {
    pass = oldPass;
  }
  String srvHost = server.hasArg("srv_host") ? server.arg("srv_host") : "";
  srvHost.trim();
  long parsedPort = server.hasArg("srv_port") ? server.arg("srv_port").toInt() : 5000;
  uint16_t srvPort = (parsedPort > 0 && parsedPort <= 65535) ? (uint16_t)parsedPort : 5000;

  if (ssid.length() == 0) {
    server.send(400, "text/plain", "SSID cannot be empty");
    return;
  }
  if (!writeWifiCredentials(ssid, pass, srvHost, srvPort)) {
    server.send(500, "text/plain", "Failed to save to NVS");
    return;
  }
  server.send(200, "text/html",
    "<html><body><h1>Saved!</h1>"
    "<p>Configuration saved to NVS. The camera will restart and connect to <b>"
    + ssid + "</b> (CV push: <b>" + (srvHost.length() ? srvHost + ":" + String(srvPort) : String("disabled")) + "</b>).</p>"
    "<p>If you need to change settings later, reconnect to AP <b>" + buildApSsid() + "</b> and visit /wifi-config.</p>"
    "<script>setTimeout(()=>{location.reload();},2000);</script>"
    "</body></html>");
  // Restart after a short delay so the response is sent.
  delay(1000);
  ESP.restart();
}

static void handleWifiReset() {
  clearWifiCredentials();
  server.send(200, "text/html",
    "<html><body><h1>WiFi Credentials Cleared</h1>"
    "<p>NVS WiFi credentials have been removed. The camera will restart in AP-only mode.</p>"
    "<p>Connect to AP <b>" + buildApSsid() + "</b> and visit /wifi-config to set up WiFi again.</p>"
    "<script>setTimeout(()=>{location.href='/wifi-config';},3000);</script>"
    "</body></html>");
  delay(1000);
  ESP.restart();
}

// ------------------------------------------------------------------
// setup / loop.
// ------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[eye] head_counter Eye booting...");
  Serial.printf("[eye] psram=%u flash=%u\n", ESP.getPsramSize(), ESP.getFlashChipSize());
  if (LED_GPIO_NUM >= 0) { pinMode(LED_GPIO_NUM, OUTPUT); digitalWrite(LED_GPIO_NUM, LOW); }

  // 1. Grab JPEG scratch FIRST while heap is whole (before WiFi/camera HAL allocations).
  const bool hasPsram = psramFound();
  s_jpg_buf_size = hasPsram ? (64 * 1024) : (32 * 1024);
  s_jpg_quality = hasPsram ? 60 : 50;
  s_jpg_buf = (uint8_t*)(hasPsram ? ps_malloc(s_jpg_buf_size) : malloc(s_jpg_buf_size));
  if (!s_jpg_buf) Serial.println("[eye] WARN no jpg scratch (captures will 503)");
  else Serial.printf("[eye] jpg scratch %uB (%s, q=%u) heap=%u\n",
                     (unsigned)s_jpg_buf_size, hasPsram ? "PSRAM" : "DRAM",
                     (unsigned)s_jpg_quality, (unsigned)ESP.getFreeHeap());

  // 2. Bring up WiFi (STA-only if creds succeed; fallback SoftAP + DNS only if needed).
  String ssid, pass;
  s_has_saved_creds = readWifiCredentials(ssid, pass, s_srv_host, s_srv_port);
  bool staOk = false;
  if (s_has_saved_creds) {
    if (s_srv_host.length() > 0) {
      Serial.printf("[eye] CV push target: http://%s:%u/ingest\n", s_srv_host.c_str(), (unsigned)s_srv_port);
    }
    WiFi.mode(WIFI_STA);
    staOk = startSta(ssid, pass);
  } else {
    Serial.println("[eye] No saved WiFi credentials — starting AP config portal.");
  }

  if (!s_has_saved_creds || !staOk) {
    WiFi.mode(s_has_saved_creds ? WIFI_AP_STA : WIFI_AP);
    startAp();
    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(53, "*", AP_IP);
    s_ap_active = true;
  }

  startMdns();

  // Route registration (always reachable on STA IP or fallback AP IP).
  server.on("/", handleRoot);
  server.on("/jpg", handleJpg);
  server.on("/stream", handleStream);
  server.on("/tune", handleTune);
  server.on("/health", handleHealth);
  server.on("/wifi-config", HTTP_GET, handleWifiConfigGet);
  server.on("/wifi-config", HTTP_POST, handleWifiConfigPost);
  server.on("/wifi-reset", HTTP_POST, handleWifiReset);
  server.begin();

  // 3. Init camera AFTER WiFi so VSYNC frames don't overflow during STA connect wait.
  if (!initCamera()) {
    Serial.println("[eye] camera init failed, retry in 3s");
    delay(3000);
    ESP.restart();
  }

  Serial.printf("[eye] READY. mode=%s ip=%s heap=%u\n",
                s_ap_active ? (s_has_saved_creds ? "AP_STA" : "AP") : "STA",
                (WiFi.status() == WL_CONNECTED ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str(),
                (unsigned)ESP.getFreeHeap());
}

void loop() {
  // DNS captive portal processing (only when fallback AP is active).
  if (s_ap_active) {
    dnsServer.processNextRequest();
  }
  server.handleClient();

  // Background 2Hz frame capture into buffer + 2Hz outbound push to CV server (if configured).
  backgroundCapture();
  backgroundPush();

  // STA reconnect guard: if saved creds exist and STA is down, retry every 10s.
  if (s_has_saved_creds && WiFi.status() != WL_CONNECTED) {
    static unsigned long lastStaRetry = 0;
    if (millis() - lastStaRetry > 10000) {
      lastStaRetry = millis();
      Serial.println("[eye] STA retry...");
      WiFi.reconnect();
    }
  }
  delay(10);
}
