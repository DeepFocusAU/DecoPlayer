// I2S amp check: 440 Hz tone. Cycles every BCLK/LRC/DIN assignment of the
// three pins in src/config.h, 3 s each, printing the combination on serial.
// pio run -e tonetest -t upload
#include <Arduino.h>
#include <driver/i2s.h>
#include "../src/config.h"

static int16_t buf[256 * 2];
static const int P[3] = {PIN_I2S_BCLK, PIN_I2S_LRCK, PIN_I2S_DOUT};
static const int PERM[6][3] = {{0,1,2},{1,0,2},{0,2,1},{2,0,1},{1,2,0},{2,1,0}};
static int combo = -1;

void applyPins(int c) {
    i2s_pin_config_t pins = {};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = P[PERM[c][0]];
    pins.ws_io_num = P[PERM[c][1]];
    pins.data_out_num = P[PERM[c][2]];
    pins.data_in_num = I2S_PIN_NO_CHANGE;
    for (int i = 0; i < 3; i++) { gpio_reset_pin((gpio_num_t)P[i]); }
    i2s_set_pin(I2S_NUM_0, &pins);
    Serial.printf("Combo %d: BCLK %d  LRC %d  DIN %d\n", c + 1, pins.bck_io_num, pins.ws_io_num, pins.data_out_num);
}

void setup() {
    Serial.begin(115200);
    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate = 44100;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count = 8;
    cfg.dma_buf_len = 256;
    cfg.tx_desc_auto_clear = true;
    i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
}

void loop() {
    static uint32_t phase = 0, frames = 0;
    const int c = (frames / (44100 * 3)) % 6;
    if (c != combo) { combo = c; applyPins(c); }
    for (int i = 0; i < 256; i++) {
        const int16_t v = (int16_t)(16000 * sinf(2 * PI * 440 * phase / 44100.0f));
        buf[2 * i] = buf[2 * i + 1] = v;
        phase = (phase + 1) % 44100;
    }
    size_t w;
    i2s_write(I2S_NUM_0, buf, sizeof buf, &w, portMAX_DELAY);
    frames += 256;
}
