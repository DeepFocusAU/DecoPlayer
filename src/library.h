// MP3 files in the SD card root folder, naturally sorted ("2" before "10").
// Only rescan while the player is stopped (boot, after WiFi transfer).
#pragma once
#include <Arduino.h>

namespace Library {
int    scan();
int    count();
String path(int index);          // "/file.mp3"
String fileName(int index);      // "file.mp3"
String displayName(int index);   // "file" (extension stripped, '_' -> ' ')
int    indexOf(const String& fileName);   // -1 if not found
}
