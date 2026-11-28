#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------
// First-boot defaults. These are only used until settings are saved from the
// web UI (or when CONFIG_MAGIC changes, which forces a reset to defaults).
// ---------------------------------------------------------------------------
#define DEFAULT_WIFI_SSID   "nfcreader"
#define DEFAULT_WIFI_PASS   ""                  // open network
#define DEFAULT_WEB_USER    "admin"
#define DEFAULT_WEB_PASS    "admin"

#define CONFIG_MAGIC        0x4E464333          // bump to wipe saved settings

// ---------------------------------------------------------------------------
// Persistent configuration
// ---------------------------------------------------------------------------
struct DeviceConfig {
  uint32_t magic;
  char     wifiSsid[33];
  char     wifiPass[65];
  uint8_t  useStatic;      // 0 = DHCP, 1 = static
  uint8_t  ip[4];
  uint8_t  gateway[4];
  uint8_t  subnet[4];
  uint8_t  dns[4];
  char     webUser[33];
  char     webPass[65];
  char     mqttServer[65];
  char     mqttUser[65];
  char     mqttPass[65];
  char     mqttTopicTx[129];
  char     mqttTopicRx[129];
  uint16_t mqttPort;
};

extern DeviceConfig config;
extern uint32_t restartAt;       // non-zero = reboot scheduled at this millis()

void copyStr(char* dst, const char* src, size_t size);
String ipToString(const uint8_t* ip);
void loadConfig();
void saveConfig();

void handleSerial();             // USB serial settings console
extern bool serialLiveFeed;      // true while the console shows the live MQTT feed
