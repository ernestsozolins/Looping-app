#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace looping {

/**
 * A stateless click generator driven entirely by the engine's global frame
 * counter, so the metronome is sample-accurately phase-locked to the timeline
 * and to every recorded track (no independent clock to drift).
 *
 * Downbeats use a higher-pitched click than the other beats in the bar.
 */
class Metronome {
public:
    void configure(double bpm, int beatsPerBar, int32_t sampleRate);
    void setEnabled(bool e) { enabled_.store(e, std::memory_order_relaxed); }
    bool enabled() const    { return enabled_.load(std::memory_order_relaxed); }

    // Mix the click into an interleaved stereo buffer covering
    // [globalFrame, globalFrame + numFrames). Audio thread only.
    void render(float* stereo, int32_t numFrames, int64_t globalFrame) const;

private:
    void buildClick(std::vector<float>& dst, double freqHz, int32_t sampleRate);

    std::atomic<bool> enabled_{false};

    int64_t framesPerBeat_ = 0;
    int     beatsPerBar_   = 4;
    std::vector<float> downClick_;   // accent (bar start)
    std::vector<float> beatClick_;   // regular beat
};

} // namespace looping
