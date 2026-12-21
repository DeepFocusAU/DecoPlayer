// Deep sleep (the sealed housing has no power switch) and auto-shutdown.
#pragma once

namespace Power {
[[noreturn]] void sleepNow(const char* reason);   // wake with the SELECT button
void check();   // low battery and idle auto-sleep
}
