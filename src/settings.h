// Persistent settings stored in NVS (survive power loss and reflashing).
// Only the main loop task reads/writes these.
#pragma once
#include <Arduino.h>

// Optional build-time defaults (see secrets.ini)
#ifndef DEFAULT_WIFI_SSID
#define DEFAULT_WIFI_SSID ""
#endif
#ifndef DEFAULT_WIFI_PASS
#define DEFAULT_WIFI_PASS ""
#endif

struct SettingsData {
    uint8_t volume = 8;
    String  lastTrack;               // file name, so it survives file uploads
    bool    wifiHome = sizeof(DEFAULT_WIFI_SSID) > 1;   // false = hotspot, true = home network
    String  ssid = DEFAULT_WIFI_SSID;
    String  wifiPass = DEFAULT_WIFI_PASS;
    String  apPass  = "decoplayer";  // hotspot password (8+ chars, else open network)
    uint8_t screenTimeoutIdx = 1;
    uint8_t brightnessIdx = 2;
};

namespace Settings {
extern SettingsData data;

void load();
void markDirty();   // saved a few seconds later (avoids flash wear on every press)
void saveNow();
void loop();

constexpr uint8_t SCREEN_TIMEOUT_COUNT = 5;
constexpr uint8_t BRIGHTNESS_COUNT = 4;
uint32_t    screenTimeoutMs();      // 0 = never
const char* screenTimeoutLabel();
uint8_t     brightnessDuty();
const char* brightnessLabel();
}
