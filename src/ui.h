// Two-button UI. One rule everywhere:
//   MOVE   = move the highlight (right / down, wraps around)
//   SELECT = activate the highlighted item
#pragma once
#include <Arduino.h>
#include "buttons.h"

namespace UI {
void begin();
void handle(Button b);
void update();                 // call every loop; redraws only what changed
void showMessage(const char* line1, const char* line2 = nullptr);
void showProgress(int percent);   // bar under a showMessage(); for firmware updates
uint32_t lastInputMs();
}
