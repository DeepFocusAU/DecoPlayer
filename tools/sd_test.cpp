// SD card hardware check for LOLIN D32 Pro. Does not initialise the display;
// it only holds the display's CS high so the TFT stays off the bus.
// Retries every few seconds so you can reseat/swap the card while it runs.
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <driver/gpio.h>

constexpr int PIN_SD = 4;
constexpr int PIN_TFT = 14;
constexpr int PIN_TS = 12;   // touch CS on the D32 Pro TFT connector

bool tryMount(uint32_t hz) {
    SPI.begin();
    // Internal pull-ups: some cards won't answer CMD0 with a floating MISO/CS
    gpio_pullup_en((gpio_num_t)MISO);
    gpio_pullup_en((gpio_num_t)MOSI);
    gpio_pullup_en((gpio_num_t)PIN_SD);
    if (!SD.begin(PIN_SD, SPI, hz)) { SD.end(); return false; }
    Serial.printf("MOUNT OK at %u Hz, type %d, %llu MB\n", hz, SD.cardType(), SD.cardSize() >> 20);
    File root = SD.open("/");
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        Serial.printf("  %s  %u bytes\n", f.name(), (unsigned)f.size());
        f.close();
    }
    return true;
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_TFT, OUTPUT); digitalWrite(PIN_TFT, HIGH);
    pinMode(PIN_TS, OUTPUT);  digitalWrite(PIN_TS, HIGH);
    pinMode(PIN_SD, OUTPUT);  digitalWrite(PIN_SD, HIGH);
    delay(1000);   // let the card finish powering up
    Serial.println("\n--- SD test (with pull-ups) ---");
}

void loop() {
    static int attempt = 0;
    for (uint32_t hz : {400000u, 4000000u, 20000000u}) {
        if (tryMount(hz)) { Serial.println("RESULT: OK"); for (;;) delay(1000); }
    }
    Serial.printf("attempt %d: card not responding\n", ++attempt);
    delay(3000);
}
