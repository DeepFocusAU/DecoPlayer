// MP3 playback engine. Runs in its own FreeRTOS task on core 0. All calls here
// are thread-safe: they queue a command and return immediately (except stopSync).
#pragma once
#include <Arduino.h>

namespace Player {
enum class State : uint8_t { Stopped, Playing, Paused };

struct Status {
    State    state = State::Stopped;
    int      track = -1;         // index into Library, -1 = none
    uint32_t elapsedMs = 0;      // position in the track (independent of speed)
    uint32_t totalMs = 0;        // estimated length, 0 = not known yet
    uint16_t progress = 0;       // 0..1000
    uint8_t  volume = 0;
    uint8_t  speed = 1;
    bool     error = false;      // last file failed to open/decode
};

void begin(uint8_t volume);
void cue(int index);       // select a track without playing it
void play(int index);
void togglePlay();         // play / stop (stop keeps the position: PLAY resumes)
void next();
void prev();               // restarts the track if more than 3 s in, else previous track
void volumeUp();
void volumeDown();
void cycleSpeed();         // 1x -> 2x -> 3x -> 1x
bool stopSync(uint32_t timeoutMs = 2000);   // close the file; call before WiFi transfer/sleep/rescan
Status status();
}
