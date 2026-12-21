#include "settings.h"
#include <Preferences.h>

namespace {
Preferences prefs;
bool dirty = false;
uint32_t dirtySince = 0;
constexpr uint32_t SAVE_DELAY_MS = 3000;

constexpr uint32_t TIMEOUTS_MS[Settings::SCREEN_TIMEOUT_COUNT] = {30000, 60000, 120000, 300000, 0};
const char* const TIMEOUT_LABELS[Settings::SCREEN_TIMEOUT_COUNT] = {"30 sec", "1 min", "2 min", "5 min", "Never"};
constexpr uint8_t DUTIES[Settings::BRIGHTNESS_COUNT] = {48, 110, 180, 255};
const char* const BRIGHT_LABELS[Settings::BRIGHTNESS_COUNT] = {"25%", "50%", "75%", "100%"};
}

namespace Settings {
SettingsData data;

void load() {
    prefs.begin("deco", true);
    SettingsData d;
    data.volume           = min<uint8_t>(prefs.getUChar("volume", d.volume), 20);
    data.lastTrack        = prefs.getString("lastTrack", "");
    data.wifiHome         = prefs.getBool("wifiHome", d.wifiHome);
    data.ssid             = prefs.getString("ssid", d.ssid);
    data.wifiPass         = prefs.getString("wifiPass", d.wifiPass);
    data.apPass           = prefs.getString("apPass", d.apPass);
    data.screenTimeoutIdx = prefs.getUChar("scrTimeout", d.screenTimeoutIdx) % SCREEN_TIMEOUT_COUNT;
    data.brightnessIdx    = prefs.getUChar("bright", d.brightnessIdx) % BRIGHTNESS_COUNT;
    prefs.end();
}

void saveNow() {
    prefs.begin("deco", false);
    prefs.putUChar("volume", data.volume);
    prefs.putString("lastTrack", data.lastTrack);
    prefs.putBool("wifiHome", data.wifiHome);
    prefs.putString("ssid", data.ssid);
    prefs.putString("wifiPass", data.wifiPass);
    prefs.putString("apPass", data.apPass);
    prefs.putUChar("scrTimeout", data.screenTimeoutIdx);
    prefs.putUChar("bright", data.brightnessIdx);
    prefs.end();
    dirty = false;
}

void markDirty() {
    if (!dirty) dirtySince = millis();
    dirty = true;
}

void loop() {
    if (dirty && millis() - dirtySince > SAVE_DELAY_MS) saveNow();
}

uint32_t screenTimeoutMs()       { return TIMEOUTS_MS[data.screenTimeoutIdx]; }
const char* screenTimeoutLabel() { return TIMEOUT_LABELS[data.screenTimeoutIdx]; }
uint8_t brightnessDuty()         { return DUTIES[data.brightnessIdx]; }
const char* brightnessLabel()    { return BRIGHT_LABELS[data.brightnessIdx]; }
}
