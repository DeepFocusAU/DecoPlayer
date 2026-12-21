// Single 18650 Li-ion cell monitor.
#pragma once
#include <Arduino.h>

namespace Battery {
void  begin();
void  update();      // call often; samples once per second
float volts();
int   percent();     // 0-100, estimated from a Li-ion discharge curve
bool  critical();    // sustained below BATTERY_CUTOFF_V
}
