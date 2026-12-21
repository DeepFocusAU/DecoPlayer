// DecoPlayer - hardware pins and tunable constants. Change wiring here only.
#pragma once
#include <Arduino.h>

// Firmware version: bump on every release. Shown in Settings, the serial boot
// log and the web page, with the build date, so you can see what a board runs.
#define FW_VERSION "1.3.1"
inline String firmwareVersion() {
    // __DATE__ is "Dec 21 2026": show "1.3.0 21 Dec 12:40"
    const char* d = __DATE__;
    char b[40];
    snprintf(b, sizeof b, "%s %.2s %.3s %.5s", FW_VERSION, d[4] == ' ' ? d + 5 : d + 4, d, __TIME__);
    return b;
}

// ---------------------------------------------------------------------------
// Display: GMT020-02 2.0" ST7789V 240x320, wired to the LOLIN D32 Pro TFT pins
// SPI bus is shared with the onboard microSD: SCK 18, MOSI 23, MISO 19.
// ---------------------------------------------------------------------------
// NOTE: this cable has CS/DC opposite to LOLIN's TFT-port labels (found with
// tools/tft_test.cpp, config 2). Swap these back if the cable is re-made.
constexpr int      PIN_TFT_CS    = 27;
constexpr int      PIN_TFT_DC    = 14;
constexpr int      PIN_TFT_RST   = 33;
constexpr int      PIN_TFT_BL    = 32;        // backlight PWM, or display power switch (below)
// This GMT020-02 has no BLK pin: its backlight runs straight off VCC. So IO32
// drives a transistor that switches the whole display off in deep sleep.
// false = IO32 is a PWM "BLK" backlight pin instead.
constexpr bool     TFT_POWER_SWITCH       = true;
// Which switch is fitted:
//   NPN (S8050) in the display's GND wire:  ACTIVE_LOW = false, LOW_SIDE = true
//   PNP (S8550) or P-MOSFET in its VCC wire: ACTIVE_LOW = true,  LOW_SIDE = false
constexpr bool     TFT_POWER_ACTIVE_LOW   = false;  // IO32 HIGH = display on
constexpr bool     TFT_POWER_LOW_SIDE     = true;   // display lines must float in sleep
constexpr uint32_t TFT_SPI_HZ    = 10000000;  // jumper-wired bus: raise once wiring is short/soldered
constexpr uint8_t  TFT_ROTATION  = 3;         // 1 = landscape, 3 = landscape flipped 180
constexpr bool     TFT_INVERT    = true;      // set false if colours look negative

// ---------------------------------------------------------------------------
// microSD (onboard slot on D32 Pro)
// ---------------------------------------------------------------------------
constexpr int      PIN_SD_CS     = 4;
constexpr uint32_t SD_SPI_HZ     = 20000000;  // falls back to 4 / 1 MHz if the card won't start

// ---------------------------------------------------------------------------
// I2S DAC / amplifier (MAX98357A, PCM5102A, UDA1334 ...)
// ---------------------------------------------------------------------------
constexpr int      PIN_I2S_BCLK  = 13;
constexpr int      PIN_I2S_LRCK  = 15;   // strapping pin: fine as an output after boot
constexpr int      PIN_I2S_DOUT  = 22;

// ---------------------------------------------------------------------------
// Piezo pulse buttons. Both must be RTC-capable GPIOs so SELECT can wake from
// deep sleep (RTC GPIOs: 0,2,4,12-15,25-27,32-39).
// ---------------------------------------------------------------------------
constexpr gpio_num_t PIN_BTN_MOVE   = GPIO_NUM_26;  // moves the highlight
constexpr gpio_num_t PIN_BTN_SELECT = GPIO_NUM_25;  // activates; also wakes from sleep
constexpr bool       BTN_ACTIVE_LOW = true;         // pulse pulls pin to GND
constexpr uint32_t   BTN_LOCKOUT_MS = 180;          // ignore re-triggers inside this window

// ---------------------------------------------------------------------------
// Battery: single 18650 on the D32 Pro JST connector, 100k/100k divider on GPIO35
// ---------------------------------------------------------------------------
constexpr int      PIN_BATTERY      = 35;
constexpr float    BATTERY_DIVIDER  = 2.0f;
constexpr float    BATTERY_CUTOFF_V = 3.30f;   // auto-sleep below this to protect the cell

// ---------------------------------------------------------------------------
// Behaviour
// ---------------------------------------------------------------------------
constexpr uint8_t  VOLUME_MAX              = 20;
constexpr uint8_t  VOLUME_BOOT_MIN         = 7;      // at least ~1/3 volume at power-on / wake
constexpr bool     AUTOPLAY_ON_BOOT        = true;    // start the last track at power-on / wake
constexpr uint32_t CONTROL_RESET_MS        = 15000;   // highlight returns to PLAY/STOP
constexpr uint32_t MENU_TIMEOUT_MS         = 30000;   // list screens return to Now Playing
constexpr uint32_t IDLE_SLEEP_MS           = 10UL * 60UL * 1000UL;  // not playing, no input
constexpr uint32_t PREV_RESTART_MS         = 3000;    // PREV restarts track after this
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;   // then fall back to hotspot
constexpr size_t   MAX_TRACKS              = 500;
constexpr size_t   AUDIO_BUFFER_BYTES      = 32 * 1024;  // file read-ahead (PSRAM)
constexpr int      I2S_DMA_BUFFERS         = 48;      // x128 frames = ~140 ms at 44.1 kHz: covers a
                                                      // full-screen redraw at 10 MHz (~125 ms)
constexpr const char* HOTSPOT_PREFIX       = "DecoPlayer-";
