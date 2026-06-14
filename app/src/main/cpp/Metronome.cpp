#include "Metronome.h"

#include <cmath>

namespace looping {

void Metronome::buildClick(std::vector<float>& dst, double freqHz, int32_t sampleRate) {
    // ~25 ms exponentially-decaying sine — short enough to read as a tick.
    const int32_t len = sampleRate / 40;
    dst.resize(len);
    const double twoPiF = 2.0 * M_PI * freqHz;
    for (int32_t i = 0; i < len; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double env = std::exp(-t * 80.0);          // fast decay
        dst[i] = static_cast<float>(std::sin(twoPiF * t) * env * 0.6);
    }
}

void Metronome::configure(double bpm, int beatsPerBar, int32_t sampleRate) {
    if (bpm < 20.0) bpm = 20.0;
    if (bpm > 300.0) bpm = 300.0;
    beatsPerBar_ = beatsPerBar > 0 ? beatsPerBar : 4;
    framesPerBeat_ = static_cast<int64_t>(std::llround(sampleRate * 60.0 / bpm));
    buildClick(downClick_, 1500.0, sampleRate);
    buildClick(beatClick_, 1000.0, sampleRate);
}

void Metronome::render(float* stereo, int32_t numFrames, int64_t globalFrame) const {
    if (!enabled() || framesPerBeat_ <= 0) return;

    for (int32_t i = 0; i < numFrames; ++i) {
        const int64_t g = globalFrame + i;
        if (g < 0) continue;
        const int64_t posInBeat = g % framesPerBeat_;
        const int64_t beatIndex = g / framesPerBeat_;
        const bool downbeat = (beatIndex % beatsPerBar_) == 0;
        const std::vector<float>& click = downbeat ? downClick_ : beatClick_;

        if (posInBeat < static_cast<int64_t>(click.size())) {
            const float s = click[posInBeat];
            stereo[i * 2]     += s;   // L
            stereo[i * 2 + 1] += s;   // R
        }
    }
}

} // namespace looping
