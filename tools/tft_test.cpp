// Display wiring finder. Cycles through likely CS/DC/SPI-mode combinations.
// Each config paints a big number on red/green/blue stripes and holds it for
// ~5 s, then moves on. The number that shows a clean picture is the right wiring.
#include <Arduino.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>

struct Cfg { int cs; int dc; uint8_t mode; const char* what; };
const Cfg cfgs[] = {
    {14, 27, SPI_MODE0, "CS=14 DC=27 mode0 (LOLIN standard)"},
    {27, 14, SPI_MODE0, "CS=27 DC=14 mode0 (CS/DC swapped)"},
    {14, 27, SPI_MODE3, "CS=14 DC=27 mode3"},
    {27, 14, SPI_MODE3, "CS=27 DC=14 mode3"},
};
constexpr int PIN_RST = 33;
constexpr int PIN_SD_CS = 4;

void setup() {
    Serial.begin(115200);
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);   // keep SD card off the bus
}

void loop() {
    for (size_t i = 0; i < sizeof(cfgs) / sizeof(cfgs[0]); i++) {
        const Cfg& c = cfgs[i];
        // park both candidate pins high so the "other" one never selects the display
        pinMode(14, OUTPUT); digitalWrite(14, HIGH);
        pinMode(27, OUTPUT); digitalWrite(27, HIGH);
        Serial.printf("Config %u: %s\n", (unsigned)(i + 1), c.what);

        Adafruit_ST7789* tft = new Adafruit_ST7789(&SPI, c.cs, c.dc, PIN_RST);
        tft->init(240, 320, c.mode);
        tft->setSPISpeed(4000000);
        tft->setRotation(0);
        tft->fillRect(0, 0, 80, 320, ST77XX_RED);
        tft->fillRect(80, 0, 80, 320, ST77XX_GREEN);
        tft->fillRect(160, 0, 80, 320, ST77XX_BLUE);
        tft->fillRect(40, 100, 160, 120, ST77XX_BLACK);
        tft->setTextColor(ST77XX_WHITE);
        tft->setTextSize(10);
        tft->setCursor(95, 125);
        tft->print(i + 1);
        delete tft;
        delay(5000);
    }
}
