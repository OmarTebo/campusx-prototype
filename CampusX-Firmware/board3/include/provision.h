#ifndef PROVISION_H
#define PROVISION_H

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>

// ---------------------------------------------------------------------------
// Provisioning state machine
// ---------------------------------------------------------------------------
enum ProvState {
    PROV_BOOT,            // reading NVS, deciding path
    PROV_AP_MODE,         // softAP + captive portal, awaiting config
    PROV_STA_CONNECTING,  // Wi-Fi station connecting
    PROV_STA_CONNECTED,   // Wi-Fi connected, MQTT not yet
    PROV_MQTT_CONNECT,    // MQTT broker connected
    PROV_RUN              // fully operational
};

struct ProvConfig {
    char wifi_ssid[32]   = "";
    char wifi_pass[64]   = "";
    char mqtt_host[32]   = "127.0.0.1";
    uint16_t mqtt_port   = 1883;
    char http_host[32]   = "127.0.0.1";
    uint16_t http_port   = 3000;
    char device_code[32] = "esp32-lab-03";
    char node_code[32]   = "node-lab-03";
    bool configured      = false;
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------
extern ProvConfig g_prov;
extern ProvState g_prov_state;
extern IPAddress g_ap_ip;
extern IPAddress g_sta_ip;
extern WebServer g_prov_server;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------
void prov_begin();          // call from setup()
void prov_run();            // call from loop() — non-blocking
bool prov_is_configured();
bool prov_wifi_connected();
const char* prov_get_mqtt_host();
uint16_t prov_get_mqtt_port();
const char* prov_get_device_code();
const char* prov_get_node_code();
void prov_reset();          // wipe NVS, reboot into AP_MODE

#endif // PROVISION_H
