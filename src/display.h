// GMT020-02 (ST7789V) panel and PWM backlight.
#pragma once
#include <Adafruit_ST7789.h>

extern Adafruit_ST7789 tft;

namespace Display {
constexpr int W = 320;
constexpr int H = 240;

void powerOn();                    // first thing in setup(): before the SD card mounts
void begin();
void setBacklight(uint8_t duty);   // 0 = off
void applyBrightness();            // from Settings
void prepareDeepSleep();           // panel sleep + hold backlight off through deep sleep
}
