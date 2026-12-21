// Two piezo pulse buttons. Piezo switches only give a short pulse (no hold),
// so every press is a single interrupt-captured event.
#pragma once
#include <Arduino.h>

enum class Button : uint8_t { Move, Select };

namespace Buttons {
void begin();
uint32_t edges(int idx);   // 0 = MOVE, 1 = SELECT: raw pulse edges since boot
bool poll(Button& out);   // true if a press is waiting
}
