#include "power.h"
#include "battery.h"
#include "config.h"
#include "display.h"
#include "netservice.h"
#include "player.h"
#include "settings.h"
#include "ui.h"
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace Power {
void sleepNow(const char* reason) {
    Player::stopSync();
    Net::stop();
    Settings::saveNow();

    UI::showMessage(reason, "Press ENTER to wake");
    delay(2000);
    Display::prepareDeepSleep();

    // Keep the button's pull resistor alive in deep sleep and wake on its pulse
    const int level = BTN_ACTIVE_LOW ? 0 : 1;
    rtc_gpio_init(PIN_BTN_SELECT);
    rtc_gpio_set_direction(PIN_BTN_SELECT, RTC_GPIO_MODE_INPUT_ONLY);
    if (BTN_ACTIVE_LOW) { rtc_gpio_pullup_en(PIN_BTN_SELECT); rtc_gpio_pulldown_dis(PIN_BTN_SELECT); }
    else                { rtc_gpio_pulldown_en(PIN_BTN_SELECT); rtc_gpio_pullup_dis(PIN_BTN_SELECT); }
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    esp_sleep_enable_ext0_wakeup(PIN_BTN_SELECT, level);
    esp_deep_sleep_start();
}

void check() {
    if (Battery::critical()) sleepNow("Battery low");

    const bool playing = Player::status().state == Player::State::Playing;
    if (!playing && !Net::active() && millis() - UI::lastInputMs() > IDLE_SLEEP_MS)
        sleepNow("Sleeping");
}
}
