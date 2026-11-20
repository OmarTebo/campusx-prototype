// main.cpp — head_counter Eye: dumb JPEG streamer, Brain (PC) does all AI.
// Target: Hiwonder ESP32-S3 CAM (carrier v1.0, CH340 USB-C) + GC2145 TY-G2145-21MM (no HW JPEG).
// Pins: CAMERA_MODEL_HIWONDER_S3 (== ESP32S3_EYE, from Hiwonder FaceDetection source).
// Flow: sensor RGB565 in DRAM -> frame2jpg_cb() chunks -> HTTP.
// Endpoints: GET / (status), GET /jpg (single JPEG), GET /stream (MJPEG), GET /health (JSON)
// See head_counter/docs/03-api-reference.md + 04-deep-dive.md for contract.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "esp_camera.h"
#include "camera_pins.h"
#include "wifi_secrets.h"

static WebServer server(80);

// Bounds for MJPEG multipart stream. Must match docs/03-api-reference.md.
static const char* STREAM_BOUNDARY = "frame";
static const char* STREAM_MIMETYPE = "multipart/x-mixed-replace;boundary=frame";

// Soft-JPEG quality (0-100, higher=better=bigger). 60 ~= 20-35KB @240x240, fits DRAM heap.
static const uint8_t JPG_QUALITY = 60;
// 240x240 RGB565 = 115200B fb (Hiwonder's own example size). QVGA 153600B starves
// DRAM heap (no PSRAM) -> frame2jpg malloc fails -> 14B "capture failed".
static framesize_t BOOT_FRAMESIZE = FRAMESIZE_240X240;

static bool initCamera() {
  camera_config_t config;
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
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = XCLK_FREQ_HZ;
  // GC2145 has no JPEG encoder: capture RGB565, encode to JPEG per-request via frame2jpg().
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = BOOT_FRAMESIZE;
  config.jpeg_quality = 12;  // unused for RGB565, kept for API compat
  config.fb_count = 1;       // 1 is enough for 1Hz polling, saves RAM
  // NOTE 2026-10-16: module PSRAM fails ID probe (quad+octal) -> DRAM framebuffers.
  // QVGA RGB565 = 153600B fits 320KB DRAM (Arduino ~59KB). VGA (614KB) does NOT - keep QVGA.
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[eye] camera init failed 0x%x (check pins/sensor/PSRAM)\n", err);
    return false;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s) {
    Serial.printf("[eye] sensor PID=0x%04x (expect 0x2145 GC2145)\n", s->id.PID);
    // Baked 2026-10-17 live-tune (room 240x240, warm indoor light):
    // saturation -1 kills GC2145 green cast, ae_level +1 lifts shadows.
    // (Orbit: /tune?s=-1&ae=1 beat s=-2/ae=2 and b=1/s=-1/ae=1 side-by-side.)
    s->set_brightness(s, 0);
    s->set_contrast(s, 0);
    s->set_saturation(s, -1);
    s->set_gain_ctrl(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_awb_gain(s, 1);
    s->set_ae_level(s, 1);
    s->set_aec_value(s, 300);
  }
  Serial.println("[eye] camera init OK (RGB565, soft-JPEG on serve)");
  return true;
}

static bool connectWiFi() {
  WiFi.setHostname(WIFI_HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // hotspot streaming needs no modem-sleep
  if (strlen(WIFI_STATIC_IP) > 0) {
    IPAddress ip; ip.fromString(WIFI_STATIC_IP);
    IPAddress gw(ip[0], ip[1], ip[2], 1);
    IPAddress sn(255, 255, 255, 0);
    WiFi.config(ip, gw, sn);
  }
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[eye] WiFi connecting to %s", WIFI_SSID);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_TIMEOUT_MS) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[eye] WiFi FAILED (check SSID/pass/2.4GHz)");
    return false;
  }
  Serial.printf("[eye] WiFi OK ip=%s rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  if (MDNS.begin(WIFI_HOSTNAME)) Serial.printf("[eye] mDNS http://%s.local\n", WIFI_HOSTNAME);
  return true;
}

// Capture one frame, soft-encode to STATIC JPEG scratch via frame2jpg_cb().
// Returns false on capture/encode failure. Output lives in s_jpg_buf/s_jpg_len
// (single-threaded WebServer: safe, no free needed).
// Static JPEG scratch: to_jpg() mallocs one big block (~57KB @240x240) which fails on
// fragmented DRAM heap (no PSRAM). frame2jpg_cb() uses small internal blocks and
// streams chunks into this preallocated buffer (grabbed at boot when heap is whole).
#define JPG_BUF_SIZE (64 * 1024)
static uint8_t* s_jpg_buf = nullptr;
static size_t s_jpg_len = 0;
static size_t jpg_chunk_cb(void* /*arg*/, size_t index, const void* data, size_t len) {
  if (!s_jpg_buf || index + len > JPG_BUF_SIZE) return 0;
  memcpy(s_jpg_buf + index, data, len);
  s_jpg_len = index + len;
  return len;
}

static bool captureJpeg(const uint8_t** outJpg, size_t* outLen) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { Serial.println("[eye] fb_get NULL"); return false; }
  s_jpg_len = 0;
  bool ok = frame2jpg_cb(fb, JPG_QUALITY, jpg_chunk_cb, nullptr);
  if (!ok || s_jpg_len == 0)
    Serial.printf("[eye] frame2jpg_cb fail fb=%dx%d fmt=%d heap=%u\n",
                  fb->width, fb->height, fb->format, (unsigned)ESP.getFreeHeap());
  esp_camera_fb_return(fb);
  *outJpg = s_jpg_buf;
  *outLen = s_jpg_len;
  return ok && s_jpg_len > 0;
}

static void handleRoot() {
  char html[768];
  snprintf(html, sizeof(html),
    "<html><head><title>esp-counter Eye</title></head><body>"
    "<h1>esp-counter Eye (Hiwonder ESP32-S3 + GC2145)</h1>"
    "<p>ip=%s rssi=%d uptime=%lus free=%u</p>"
    "<ul><li><a href='/jpg'>/jpg</a> single JPEG (PC polls this)</li>"
    "<li><a href='/stream'>/stream</a> MJPEG debug in browser</li>"
    "<li><a href='/tune'>/tune</a> live sensor tune (see source for params)</li>"
    "<li><a href='/health'>/health</a> JSON</li></ul>"
    "<img src='/jpg' width='320'/>"
    "</body></html>",
    WiFi.localIP().toString().c_str(), WiFi.RSSI(),
    (unsigned long)(millis() / 1000), (unsigned)ESP.getFreeHeap());
  server.send(200, "text/html", html);
}

static void handleJpg() {
  // Optional ?flash=1 blips white LED for dark test (classic boards only; S3 carrier has none).
  bool flash = server.hasArg("flash") && server.arg("flash") == "1" && LED_GPIO_NUM >= 0;
  if (flash) { digitalWrite(LED_GPIO_NUM, HIGH); delay(80); }
  const uint8_t* jpg = nullptr; size_t len = 0;
  bool ok = captureJpeg(&jpg, &len);
  if (flash) digitalWrite(LED_GPIO_NUM, LOW);
  if (!ok) { server.send(503, "text/plain", "capture failed"); return; }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send_P(200, "image/jpeg", (const char*)jpg, len);
}

// Live sensor tune (no reflash): /tune?b=-1&c=1&s=0&ae=1&agc=4&wb=1&vf=0&hm=0
// b/c/s: -2..2 brightness/contrast/saturation | ae: -2..2 exposure level
// agc: 0..6 gain ceiling (2x..128x) | wb/vf/hm: 0/1 awb/vflip/hmirror | aecv: manual exposure (with exposure_ctrl on, biases auto)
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
  char js[256];
  snprintf(js, sizeof(js),
    "{\"ok\":true,\"hint\":\"GET /jpg to see effect, bake winners into initCamera()\"}");
  server.send(200, "application/json", js);
}

static void handleHealth() {
  char js[256];
  snprintf(js, sizeof(js),
    "{\"ok\":true,\"hostname\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"uptime_s\":%lu,\"free_heap\":%u,\"psram\":%u}",
    WIFI_HOSTNAME, WiFi.localIP().toString().c_str(), WiFi.RSSI(),
    (unsigned long)(millis() / 1000),
    (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getPsramSize());
  server.send(200, "application/json", js);
}

static void handleStream() {
  WiFiClient client = server.client();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  // Manual chunked MJPEG: send headers once, then boundary parts until client drops.
  String head = String("HTTP/1.1 200 OK\r\nContent-Type: ") + STREAM_MIMETYPE +
                "\r\nAccess-Control-Allow-Origin: *\r\n\r\n";
  client.print(head);
  uint32_t frames = 0; uint32_t t0 = millis();
  while (client.connected()) {
    const uint8_t* jpg = nullptr; size_t len = 0;
    if (!captureJpeg(&jpg, &len)) { delay(200); continue; }
    client.printf("--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", STREAM_BOUNDARY, (unsigned)len);
    client.write(jpg, len);
    client.print("\r\n");
    frames++;
    // ~5 FPS cap for stream; /jpg polling path is the counted path (1Hz).
    delay(200);
    // Safety: reboot stream handler every 5 min so a stuck browser can't leak.
    if (millis() - t0 > 300000UL) break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[eye] head_counter Eye booting...");
  Serial.printf("[eye] psram=%u flash=%u\n", ESP.getPsramSize(), ESP.getFlashChipSize());
  if (LED_GPIO_NUM >= 0) { pinMode(LED_GPIO_NUM, OUTPUT); digitalWrite(LED_GPIO_NUM, LOW); }
  if (!initCamera()) {
    Serial.println("[eye] camera init failed, retry in 3s (check flex cable + pins)");
    delay(3000);
    ESP.restart();
  }
  // Grab JPEG scratch NOW (heap still whole). 64KB for 240x240 q60 (~25KB typical).
  s_jpg_buf = (uint8_t*)malloc(JPG_BUF_SIZE);
  if (!s_jpg_buf) Serial.println("[eye] WARN no jpg scratch (captures will 503)");
  else Serial.printf("[eye] jpg scratch %uB heap=%u\n", JPG_BUF_SIZE, (unsigned)ESP.getFreeHeap());
  if (!connectWiFi()) { for (;;) { delay(1000); Serial.println("[eye] HALT no wifi"); } }
  server.on("/", handleRoot);
  server.on("/jpg", handleJpg);
  server.on("/stream", handleStream);
  server.on("/tune", handleTune);
  server.on("/health", handleHealth);
  server.begin();
  Serial.printf("[eye] READY poll http://%s/jpg\n", WiFi.localIP().toString().c_str());
}

void loop() {
  server.handleClient();
  // Reconnect guard for flaky home WiFi / hotspot swaps.
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[eye] wifi lost, reconnecting...");
    WiFi.reconnect();
    delay(2000);
  }
}
