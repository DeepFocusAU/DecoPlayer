// DecoPlayer - underwater MP3 player
// LOLIN D32 Pro V2.0.0 + GMT020-02 ST7789 + I2S DAC + two piezo pulse buttons.
//
// Tasks:
//   core 0, "audio" task : MP3 decode (player.cpp)
//   core 1, Arduino loop : buttons, UI, battery, WiFi transfer, settings
#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include "battery.h"
#include "buttons.h"
#include "config.h"
#include "display.h"
#include "library.h"
#include "netservice.h"
#include "player.h"
#include "power.h"
#include "settings.h"
#include "ui.h"

namespace {
// Persist volume and current track (by file name) when the player changes them
void syncSettings() {
    const Player::Status s = Player::status();
    SettingsData& d = Settings::data;
    if (s.volume != d.volume) { d.volume = s.volume; Settings::markDirty(); }
    if (s.track >= 0 && !Net::active()) {
        const String name = Library::fileName(s.track);
        if (name.length() && name != d.lastTrack) { d.lastTrack = name; Settings::markDirty(); }
    }
}

// A mount can succeed while bigger reads are still corrupt on a marginal bus,
// so also require that the root directory lists at least one entry.
bool rootReadable() {
    File root = SD.open("/");
    if (!root || !root.isDirectory()) return false;
    File f = root.openNextFile();
    const bool ok = (bool)f;
    f.close();
    root.close();
    return ok;
}

// Try the configured speed first, then slower ones (long wires, marginal cards)
bool tryMountCard() {
    constexpr uint32_t speeds[] = {SD_SPI_HZ, 4000000, 1000000, 400000};
    for (uint32_t hz : speeds) {
        SPI.begin();
        // Weak internal pull-ups help marginal cards answer the first command
        gpio_pullup_en((gpio_num_t)MISO);
        gpio_pullup_en((gpio_num_t)MOSI);
        gpio_pullup_en((gpio_num_t)PIN_SD_CS);
        if (SD.begin(PIN_SD_CS, SPI, hz) && !rootReadable() && hz != 400000) {
            Serial.printf("SD mounted at %u Hz but directory unreadable, slowing down\n", (unsigned)hz);
            SD.end();
            continue;
        }
        if (SD.cardType() != CARD_NONE) {
            static const char* types[] = {"none", "MMC", "SD", "SDHC", "unknown"};
            const uint8_t t = min<uint8_t>(SD.cardType(), 4);
            Serial.printf("SD mounted at %u Hz: %s, %llu MB\n", (unsigned)hz, types[t],
                          SD.cardSize() / (1024ULL * 1024ULL));
            return true;
        }
        Serial.printf("SD mount failed at %u Hz\n", (unsigned)hz);
        SD.end();
    }
    return false;
}
}

void setup() {
    Serial.begin(115200);
    Serial.printf("\nDecoPlayer firmware %s\n", firmwareVersion().c_str());
    if (TFT_POWER_SWITCH)
        Serial.printf("Display: power switch on IO%d (%s side, on = %s)\n", PIN_TFT_BL,
                      TFT_POWER_LOW_SIDE ? "GND" : "VCC", TFT_POWER_ACTIVE_LOW ? "LOW" : "HIGH");
    WiFi.mode(WIFI_OFF);     // radio only on while WiFi file transfer is open
    btStop();
    Display::powerOn();      // display must be powered before the shared SPI bus is used

    // Mount the SD card BEFORE any display traffic: SPI clocks on the shared bus
    // before the card's first command can leave it unresponsive.
    pinMode(PIN_TFT_CS, OUTPUT);
    digitalWrite(PIN_TFT_CS, HIGH);   // display ignores the bus while CS is high
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);
    delay(50);                        // card power-up
    bool cardOk = tryMountCard();

    Settings::load();
    Display::begin();
    UI::showMessage("DecoPlayer", "Starting...");
    Buttons::begin();
    Battery::begin();

    // Retry a few times, then start anyway: WiFi transfer and firmware updates
    // must stay reachable on a sealed unit even if the card has failed.
    for (int attempt = 0; !cardOk && attempt < 3; attempt++) {
        UI::showMessage("No SD card", "Check card, retrying...");
        delay(2000);
        cardOk = tryMountCard();
    }
    if (!cardOk) {
        Serial.println("SD: no card, starting without one");
        UI::showMessage("No SD card", "Starting without music");
        delay(1500);
    }
    Library::scan();

    Player::begin(max(Settings::data.volume, VOLUME_BOOT_MIN));
    const int last = Library::indexOf(Settings::data.lastTrack);
    if (AUTOPLAY_ON_BOOT && Library::count() > 0) Player::play(last >= 0 ? last : 0);
    else Player::cue(last >= 0 ? last : 0);

    UI::begin();
}

void loop() {
    Button b;
    while (Buttons::poll(b)) {
        Serial.printf("Button: %s\n", b == Button::Move ? "MOVE" : "SELECT");
        UI::handle(b);
    }
    // Bench testing over USB serial: 'm' = MOVE, 's' = SELECT
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == 'm' || c == 'M') UI::handle(Button::Move);
        else if (c == 's' || c == 'S') UI::handle(Button::Select);
    }

    // Once-a-second player status on serial (bench diagnostics)
    static uint32_t lastStatus = 0;
    if (millis() - lastStatus > 1000) {
        lastStatus = millis();
        const Player::Status s = Player::status();
        static const char* states[] = {"STOPPED", "PLAYING", "PAUSED"};
        Serial.printf("Player: %s track=%d elapsed=%lus vol=%u/%u speed=%ux err=%d | MOVE io%d=%d edges=%u  SELECT io%d=%d edges=%u\n",
                      states[(int)s.state], s.track, (unsigned long)(s.elapsedMs / 1000),
                      s.volume, VOLUME_MAX, s.speed, s.error,
                      (int)PIN_BTN_MOVE, digitalRead(PIN_BTN_MOVE), (unsigned)Buttons::edges(0),
                      (int)PIN_BTN_SELECT, digitalRead(PIN_BTN_SELECT), (unsigned)Buttons::edges(1));
    }

    Net::loop();
    UI::update();
    Battery::update();
    syncSettings();
    Settings::loop();
    Power::check();

    delay(Net::active() ? 1 : 5);   // web server wants frequent servicing
}
