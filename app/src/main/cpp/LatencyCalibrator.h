#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace looping {

/**
 * Measures end-to-end round-trip latency by a loopback test:
 *
 *   1. The engine emits a short tone-burst "probe" into the OUTPUT stream.
 *   2. That sound travels: app -> mixer -> DAC -> speaker -> air ->
 *      mic -> ADC -> app INPUT stream.
 *   3. We record the input for a fixed window and cross-correlate it against
 *      the known probe template. The lag of the correlation peak IS the
 *      round-trip latency in frames.
 *
 * For best results the user holds the phone mic near the speaker (or uses a
 * physical loopback cable / the H2n monitor out). The same number can also be
 * derived analytically from Oboe's reported stream latencies (see
 * AudioEngine::estimateRoundTripFrames) — this class is the empirical path that
 * also captures acoustic + Bluetooth delay the OS cannot report.
 *
 * Threading: emitProbe()/captureInput() run on the audio thread.
 * computeResultFrames() runs on the UI thread once captureComplete() is true.
 */
class LatencyCalibrator {
public:
    void start(int32_t sampleRate);
    bool active() const { return active_.load(std::memory_order_acquire); }
    bool captureComplete() const { return captureComplete_.load(std::memory_order_acquire); }

    // Audio thread: write the probe into the stereo output buffer.
    void emitProbe(float* stereo, int32_t numFrames);

    // Audio thread: feed captured mono input.
    void captureInput(const float* mono, int32_t numFrames);

    // UI thread: returns measured round-trip latency in frames, or -1 if the
    // correlation was too weak to trust (e.g. mic not near speaker).
    int32_t computeResultFrames();

    void cancel();

private:
    std::atomic<bool> active_{false};
    std::atomic<bool> captureComplete_{false};

    int32_t sampleRate_ = 48000;
    std::vector<float> probe_;     // reference template
    std::vector<float> capture_;   // recorded input window
    size_t emitPos_ = 0;
    size_t capturePos_ = 0;
};

} // namespace looping
