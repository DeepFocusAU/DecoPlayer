#include "player.h"
#include "config.h"
#include "dsp_output.h"
#include "library.h"
#include <AudioFileSourceBuffer.h>
#include <AudioFileSourceID3.h>
#include <AudioFileSourceSD.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>

namespace {
enum class Cmd : uint8_t { Cue, Play, Toggle, Next, Prev, VolUp, VolDown, Speed, Stop };
struct Command { Cmd cmd; int16_t arg; };

QueueHandle_t queue;
SemaphoreHandle_t stopAck;
portMUX_TYPE statusMux = portMUX_INITIALIZER_UNLOCKED;
Player::Status shared;   // copy visible to other tasks (guarded by statusMux)

// ---- everything below is touched only by the audio task ----
Player::Status st;
AudioOutputI2S* i2s = nullptr;
DspOutput* out = nullptr;
AudioGeneratorMP3* mp3 = nullptr;
AudioFileSourceSD* file = nullptr;
AudioFileSourceID3* id3 = nullptr;
AudioFileSourceBuffer* buffer = nullptr;
uint8_t* bufferMem = nullptr;
uint32_t dataStart = 0;      // byte offset where audio began (after ID3 tag)
bool dataStartKnown = false;

void send(Cmd c, int16_t arg = 0) {
    Command cmd{c, arg};
    xQueueSend(queue, &cmd, pdMS_TO_TICKS(50));
}

void closeTrack() {
    if (mp3) { if (mp3->isRunning()) mp3->stop(); delete mp3; mp3 = nullptr; }
    delete buffer; buffer = nullptr;
    delete id3;    id3 = nullptr;
    delete file;   file = nullptr;
}

int wrap(int i) {
    const int n = Library::count();
    return n == 0 ? -1 : (i % n + n) % n;
}

bool tryOpen(int index) {
    String p = Library::path(index);
    file = new AudioFileSourceSD(p.c_str());
    if (!file->isOpen()) return false;
    id3 = new AudioFileSourceID3(file);
    buffer = bufferMem ? new AudioFileSourceBuffer(id3, bufferMem, AUDIO_BUFFER_BYTES)
                       : new AudioFileSourceBuffer(id3, 8192);
    mp3 = new AudioGeneratorMP3();
    out->resetCount();
    dataStartKnown = false;
    return mp3->begin(buffer, out);
}

// Opens index (wrapping); unplayable files are skipped, giving up after one
// full pass so a card of bad files can't loop forever.
void openTrack(int index) {
    const int attempts = max(Library::count(), 1);
    for (int a = 0; a < attempts; a++) {
        closeTrack();
        st.elapsedMs = st.totalMs = 0;
        st.progress = 0;
        st.track = wrap(index + a);
        if (st.track < 0) break;
        if (tryOpen(st.track)) {
            st.state = Player::State::Playing;
            st.error = false;
            return;
        }
        log_w("Cannot play %s", Library::path(st.track).c_str());
        st.error = true;
    }
    closeTrack();
    st.state = Player::State::Stopped;
}

void updateProgress() {
    if (!file || !buffer || out->rate() <= 0) return;
    const uint64_t samples = out->samplesIn();
    st.elapsedMs = (uint32_t)(samples * 1000ULL / (uint32_t)out->rate());

    const uint32_t size = file->getSize();
    const uint32_t fill = buffer->getFillLevel();
    const uint32_t raw = file->getPos();
    const uint32_t pos = raw > fill ? raw - fill : 0;
    if (!dataStartKnown && samples > 0) { dataStart = pos; dataStartKnown = true; }
    if (!dataStartKnown || size <= dataStart) return;

    const uint32_t played = pos > dataStart ? pos - dataStart : 0;
    const uint32_t audioBytes = size - dataStart;
    st.progress = (uint16_t)min<uint64_t>(1000, (uint64_t)played * 1000ULL / audioBytes);
    // Byte-rate estimate of the length: exact for CBR, close for VBR
    if (st.elapsedMs > 3000 && played > 8192)
        st.totalMs = (uint32_t)((uint64_t)st.elapsedMs * audioBytes / played);
}

void applyVolume() { out->setVolume(st.volume, VOLUME_MAX); }

void handle(const Command& c) {
    using Player::State;
    switch (c.cmd) {
        case Cmd::Cue:
            closeTrack();
            st.state = State::Stopped;
            st.track = wrap(c.arg);
            st.elapsedMs = st.totalMs = 0;
            st.progress = 0;
            break;
        case Cmd::Play:
            openTrack(c.arg);
            break;
        case Cmd::Toggle:
            if (st.state == State::Playing) st.state = State::Paused;   // DMA auto-clears -> silence
            else if (st.state == State::Paused && mp3) st.state = State::Playing;
            else openTrack(st.track < 0 ? 0 : st.track);
            break;
        case Cmd::Next:
            openTrack(st.track + 1);
            break;
        case Cmd::Prev:
            openTrack(st.elapsedMs > PREV_RESTART_MS ? st.track : st.track - 1);
            break;
        case Cmd::VolUp:
            if (st.volume < VOLUME_MAX) { st.volume++; applyVolume(); }
            break;
        case Cmd::VolDown:
            if (st.volume > 0) { st.volume--; applyVolume(); }
            break;
        case Cmd::Speed:
            st.speed = st.speed >= 3 ? 1 : st.speed + 1;
            out->setSpeed(st.speed);
            break;
        case Cmd::Stop:
            closeTrack();
            st.state = State::Stopped;
            xSemaphoreGive(stopAck);
            break;
    }
}

void publish() {
    portENTER_CRITICAL(&statusMux);
    shared = st;
    portEXIT_CRITICAL(&statusMux);
}

void audioTask(void*) {
    Command c;
    for (;;) {
        const bool playing = st.state == Player::State::Playing;
        if (xQueueReceive(queue, &c, playing ? 0 : pdMS_TO_TICKS(100)) == pdTRUE) {
            handle(c);
            while (xQueueReceive(queue, &c, 0) == pdTRUE) handle(c);
        }
        if (st.state == Player::State::Playing && mp3) {
            // loop() decodes until the I2S DMA buffer is full, then returns
            if (!mp3->isRunning() || !mp3->loop()) {
                openTrack(st.track + 1);   // end of track: continue with the next (wraps)
            }
            updateProgress();
            publish();
            vTaskDelay(1);
        } else {
            publish();
        }
    }
}
}

namespace Player {
void begin(uint8_t volume) {
    queue = xQueueCreate(16, sizeof(Command));
    stopAck = xSemaphoreCreateBinary();
    bufferMem = (uint8_t*)ps_malloc(AUDIO_BUFFER_BYTES);   // null -> falls back to 8 KB heap

    i2s = new AudioOutputI2S(0, AudioOutputI2S::EXTERNAL_I2S, I2S_DMA_BUFFERS);
    i2s->SetPinout(PIN_I2S_BCLK, PIN_I2S_LRCK, PIN_I2S_DOUT);
    out = new DspOutput(i2s);

    st.volume = min<uint8_t>(volume, VOLUME_MAX);
    applyVolume();
    publish();
    // Core 0, above the Arduino loop: UI drawing never starves the decoder.
    xTaskCreatePinnedToCore(audioTask, "audio", 10240, nullptr, 5, nullptr, 0);
}

void cue(int index)  { send(Cmd::Cue, index); }
void play(int index) { send(Cmd::Play, index); }
void togglePlay()    { send(Cmd::Toggle); }
void next()          { send(Cmd::Next); }
void prev()          { send(Cmd::Prev); }
void volumeUp()      { send(Cmd::VolUp); }
void volumeDown()    { send(Cmd::VolDown); }
void cycleSpeed()    { send(Cmd::Speed); }

bool stopSync(uint32_t timeoutMs) {
    xSemaphoreTake(stopAck, 0);   // clear any stale ack
    send(Cmd::Stop);
    return xSemaphoreTake(stopAck, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

Status status() {
    portENTER_CRITICAL(&statusMux);
    Status s = shared;
    portEXIT_CRITICAL(&statusMux);
    return s;
}
}
