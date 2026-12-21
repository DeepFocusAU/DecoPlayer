#include "buttons.h"
#include "config.h"

namespace {
QueueHandle_t events;
volatile uint32_t lastPulseMs[2] = {0, 0};
volatile uint32_t edgeCount[2] = {0, 0};   // every edge, before debounce (diagnostics)

void IRAM_ATTR onPulse(void* arg) {
    const uint32_t idx = (uint32_t)arg;
    edgeCount[idx]++;
    const uint32_t now = millis();
    if (now - lastPulseMs[idx] < BTN_LOCKOUT_MS) return;   // debounce / ringing
    lastPulseMs[idx] = now;
    Button b = idx == 0 ? Button::Move : Button::Select;
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(events, &b, &woken);
    if (woken) portYIELD_FROM_ISR();
}

void setupPin(gpio_num_t pin, uint32_t idx) {
    pinMode(pin, BTN_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
    attachInterruptArg(pin, onPulse, (void*)idx, BTN_ACTIVE_LOW ? FALLING : RISING);
}
}

namespace Buttons {
void begin() {
    events = xQueueCreate(8, sizeof(Button));
    setupPin(PIN_BTN_MOVE, 0);
    setupPin(PIN_BTN_SELECT, 1);
}

uint32_t edges(int idx) { return edgeCount[idx & 1]; }

bool poll(Button& out) {
    return xQueueReceive(events, &out, 0) == pdTRUE;
}
}
