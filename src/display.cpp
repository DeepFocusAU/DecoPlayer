#include "display.h"
#include "config.h"
#include "settings.h"
#include <driver/gpio.h>

Adafruit_ST7789 tft(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

namespace {
constexpr uint8_t BL_CHANNEL = 0;
}

namespace Display {
// An unpowered display clamps the shared SPI lines through its input diodes,
// which stops the SD card working, so power it before the card mounts.
void powerOn() {
    for (int p : {PIN_TFT_BL, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST})
        gpio_hold_dis((gpio_num_t)p);          // released from deep-sleep hold
    if (!TFT_POWER_SWITCH) return;
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, TFT_POWER_ACTIVE_LOW ? LOW : HIGH);
    delay(30);                                 // let the display's supply settle
}

void begin() {
    if (!TFT_POWER_SWITCH) {
        ledcSetup(BL_CHANNEL, 5000, 8);
        ledcAttachPin(PIN_TFT_BL, BL_CHANNEL);
        setBacklight(0);
    }

    tft.init(240, 320, SPI_MODE0);
    tft.setSPISpeed(TFT_SPI_HZ);
    tft.setRotation(TFT_ROTATION);
    tft.invertDisplay(TFT_INVERT);
    tft.cp437(true);
    tft.setTextWrap(false);
    tft.fillScreen(0x0000);
}

// With the power switch there's no dimming: the screen-off timeout blanks the
// panel instead (power can't be cut while the SD card shares the bus).
void setBacklight(uint8_t duty) {
    if (!TFT_POWER_SWITCH) { ledcWrite(BL_CHANNEL, duty); return; }
    static bool asleep = false;
    if ((duty == 0) == asleep) return;
    asleep = duty == 0;
    tft.enableSleep(asleep);
    if (!asleep) delay(120);   // ST7789 needs 120 ms after sleep-out
}

void applyBrightness() { setBacklight(Settings::brightnessDuty()); }

void prepareDeepSleep() {
    tft.fillScreen(0x0000);
    tft.enableSleep(true);
    if (TFT_POWER_SWITCH) {
        SPI.end();
        // Stop the display's lines powering it through its input diodes.
        // VCC switch: drive them low. GND switch: let them float, so the
        // display has no path to ground at all.
        for (int p : {PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST}) {
            if (TFT_POWER_LOW_SIDE) pinMode(p, INPUT);
            else { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
            gpio_hold_en((gpio_num_t)p);
        }
        if (TFT_POWER_LOW_SIDE) {   // shared SPI lines too (the SD card sleeps anyway)
            pinMode(18, INPUT);   // SCK
            pinMode(23, INPUT);   // MOSI
        }
        pinMode(PIN_TFT_BL, OUTPUT);
        digitalWrite(PIN_TFT_BL, TFT_POWER_ACTIVE_LOW ? HIGH : LOW);
    } else {
        ledcDetachPin(PIN_TFT_BL);
        pinMode(PIN_TFT_BL, OUTPUT);
        digitalWrite(PIN_TFT_BL, LOW);
    }
    gpio_hold_en((gpio_num_t)PIN_TFT_BL);
    gpio_deep_sleep_hold_en();
    if (TFT_POWER_SWITCH)
        Serial.printf("Display: power off for sleep (IO%d held %s)\n", PIN_TFT_BL,
                      digitalRead(PIN_TFT_BL) ? "HIGH" : "LOW");
    Serial.flush();
}
}
