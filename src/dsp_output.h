// AudioOutput wrapper that adds playback speed (1x/2x/3x) and volume in front
// of the real I2S output.
//
// Speed: averages N decoded samples into one output sample. The DAC keeps its
// normal sample rate, so this works with any DAC (including MAX98357A, which
// can't run at 3x44.1 kHz). Pitch rises with speed, like fast-forwarding a tape.
//
// Volume: Q16 multiplier on a 1.5 dB/step curve. That gives finer control than
// the library's 2.6 fixed-point gain, which can't produce quiet levels.
#pragma once
#include <AudioOutput.h>
#include <math.h>

class DspOutput : public AudioOutput {
public:
    explicit DspOutput(AudioOutput* sink) : sink(sink) {
        hertz = 44100; bps = 16; channels = 2;
        sink->SetGain(1.0f);
    }

    void setSpeed(uint8_t s) { speed = s < 1 ? 1 : (s > 3 ? 3 : s); }
    uint8_t getSpeed() const { return speed; }

    void setVolume(uint8_t step, uint8_t maxStep) {
        mult = step == 0 ? 0 : (int32_t)(65536.0f * powf(10.0f, (step - (int)maxStep) * 1.5f / 20.0f));
    }

    // Source samples consumed since resetCount(); divide by rate() for track time.
    uint64_t samplesIn() const { return inCount; }
    void     resetCount()      { inCount = 0; }
    int      rate() const      { return hertz; }

    bool SetRate(int hz) override            { hertz = hz; return sink->SetRate(hz); }
    bool SetBitsPerSample(int b) override    { bps = b; return sink->SetBitsPerSample(b); }
    bool SetChannels(int c) override         { channels = c; return sink->SetChannels(c); }
    bool SetGain(float) override             { return true; }   // volume handled here
    bool begin() override                    { resetDsp(); return sink->begin(); }
    bool stop() override                     { resetDsp(); return sink->stop(); }
    void flush() override                    { sink->flush(); }
    bool loop() override                     { return sink->loop(); }

    bool ConsumeSample(int16_t sample[2]) override {
        // A previous output sample was refused by a full DMA buffer: retry it
        // first and refuse new input until it's accepted (generator retries).
        if (pendingValid) {
            if (!sink->ConsumeSample(pending)) return false;
            pendingValid = false;
        }
        inCount++;
        acc[0] += sample[0];
        acc[1] += sample[1];
        if (++accN < speed) return true;

        pending[0] = scale(acc[0] / accN);
        pending[1] = scale(acc[1] / accN);
        acc[0] = acc[1] = 0;
        accN = 0;
        if (!sink->ConsumeSample(pending)) pendingValid = true;
        return true;
    }

private:
    int16_t scale(int32_t s) const {
        int32_t v = (int32_t)(((int64_t)s * mult) >> 16);
        return v > 32767 ? 32767 : (v < -32767 ? -32767 : (int16_t)v);
    }
    void resetDsp() { pendingValid = false; accN = 0; acc[0] = acc[1] = 0; }

    AudioOutput* sink;
    uint8_t  speed = 1;
    int32_t  mult = 65536;
    int32_t  acc[2] = {0, 0};
    uint8_t  accN = 0;
    int16_t  pending[2] = {0, 0};
    bool     pendingValid = false;
    uint64_t inCount = 0;
};
