#include "battery.h"
#include "config.h"

namespace {
float filtered = 0;
uint32_t lastSample = 0;
uint8_t lowCount = 0;

struct Point { float v; int pct; };
// Typical 18650 resting curve under light load
constexpr Point CURVE[] = {
    {4.20f, 100}, {4.10f, 90}, {4.00f, 80}, {3.92f, 70}, {3.85f, 60}, {3.79f, 50},
    {3.75f, 40},  {3.70f, 30}, {3.65f, 20}, {3.55f, 10}, {3.40f, 5},  {3.30f, 0},
};

float readVolts() {
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATTERY);
    return (mv / 8.0f) * BATTERY_DIVIDER / 1000.0f;
}
}

namespace Battery {
void begin() {
    analogSetPinAttenuation(PIN_BATTERY, ADC_11db);
    filtered = readVolts();
    lastSample = millis();
}

void update() {
    if (millis() - lastSample < 1000) return;
    lastSample = millis();
    filtered = filtered * 0.85f + readVolts() * 0.15f;
    // Require ~20 s below cutoff so a load spike doesn't trigger shutdown
    lowCount = filtered < BATTERY_CUTOFF_V ? min<uint8_t>(lowCount + 1, 255) : 0;
}

float volts() { return filtered; }

int percent() {
    const float v = filtered;
    if (v >= CURVE[0].v) return 100;
    for (size_t i = 1; i < sizeof(CURVE) / sizeof(CURVE[0]); i++) {
        if (v >= CURVE[i].v) {
            const Point& hi = CURVE[i - 1];
            const Point& lo = CURVE[i];
            return lo.pct + (int)((v - lo.v) / (hi.v - lo.v) * (hi.pct - lo.pct));
        }
    }
    return 0;
}

bool critical() { return lowCount >= 20; }
}
