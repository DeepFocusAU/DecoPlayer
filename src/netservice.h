// WiFi file transfer: a web page for uploading and deleting MP3s on the card.
// Only runs while the WiFi transfer screen is open (WiFi is off otherwise, to
// save power). Playback is stopped first because uploads need the SD card.
//
// Two modes (Settings > WiFi):
//   Home network (default): joins your WiFi by DHCP; open the URL on the screen
//   Hotspot: the player becomes an access point for a phone to join
#pragma once
#include <Arduino.h>

namespace Net {
enum class Phase : uint8_t { Off, Connecting, Running };

void   start();          // non-blocking; joins home WiFi or starts the hotspot
void   stop();
void   loop();           // call as often as possible while active
bool   active();
Phase  phase();
bool   isHotspot();
bool   fellBack();       // home WiFi failed, hotspot started instead
String networkName();    // home SSID, or the hotspot's name
String url();            // "http://192.168.1.57"
String activity();       // last event, e.g. "Received song.mp3 (4.6 MB)"
String cardUsage();      // "1.2 GB used of 59 GB"
String signal();         // home WiFi strength, e.g. "good (-62 dBm)"; empty in hotspot mode
uint32_t revision();     // bumps whenever anything displayed above changes
}
