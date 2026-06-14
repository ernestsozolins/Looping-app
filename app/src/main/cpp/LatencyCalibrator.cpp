#include "LatencyCalibrator.h"

#include <cmath>

namespace looping {

void LatencyCalibrator::start(int32_t sampleRate) {
    sampleRate_ = sampleRate;

    // Probe: ~8 ms 2 kHz tone burst with a raised-cosine envelope. Short and
    // high-frequency so the correlation peak is sharp.
    const int32_t probeLen = sampleRate / 125;       // 8 ms
    probe_.resize(probeLen);
    for (int32_t i = 0; i < probeLen; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double env = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (probeLen - 1)));
        probe_[i] = static_cast<float>(std::sin(2.0 * M_PI * 2000.0 * t) * env * 0.8);
    }

    // Capture window: 400 ms is comfortably longer than any plausible
    // round-trip (wired ~20-40 ms, Bluetooth can reach 150-300 ms).
    capture_.assign(sampleRate_ * 2 / 5, 0.0f);

    emitPos_ = 0;
    capturePos_ = 0;
    captureComplete_.store(false, std::memory_order_release);
    active_.store(true, std::memory_order_release);
}

void LatencyCalibrator::emitProbe(float* stereo, int32_t numFrames) {
    if (!active()) return;
    for (int32_t i = 0; i < numFrames && emitPos_ < probe_.size(); ++i, ++emitPos_) {
        stereo[i * 2]     += probe_[emitPos_];
        stereo[i * 2 + 1] += probe_[emitPos_];
    }
}

void LatencyCalibrator::captureInput(const float* mono, int32_t numFrames) {
    if (!active()) return;
    for (int32_t i = 0; i < numFrames && capturePos_ < capture_.size(); ++i, ++capturePos_) {
        capture_[capturePos_] = mono[i];
    }
    if (capturePos_ >= capture_.size()) {
        captureComplete_.store(true, std::memory_order_release);
        active_.store(false, std::memory_order_release);   // stop emitting/capturing
    }
}

int32_t LatencyCalibrator::computeResultFrames() {
    if (!captureComplete()) return -1;

    // Normalised cross-correlation of capture against the probe template. The
    // probe was emitted starting at capture frame 0, so the lag that maximises
    // correlation equals the round-trip latency in frames.
    const size_t pLen = probe_.size();
    if (capture_.size() <= pLen) return -1;

    double probeEnergy = 0.0;
    for (float v : probe_) probeEnergy += static_cast<double>(v) * v;
    if (probeEnergy <= 1e-9) return -1;

    double bestScore = 0.0;
    int32_t bestLag = -1;
    const size_t maxLag = capture_.size() - pLen;
    for (size_t lag = 0; lag < maxLag; ++lag) {
        double dot = 0.0, energy = 0.0;
        for (size_t j = 0; j < pLen; ++j) {
            const double c = capture_[lag + j];
            dot += c * probe_[j];
            energy += c * c;
        }
        if (energy <= 1e-9) continue;
        const double score = (dot * dot) / (energy * probeEnergy);  // [0,1]
        if (score > bestScore) {
            bestScore = score;
            bestLag = static_cast<int32_t>(lag);
        }
    }

    captureComplete_.store(false, std::memory_order_release);

    // Require a confident match; otherwise the user should retry / use the
    // analytic estimate or a manual offset.
    if (bestScore < 0.25) return -1;
    return bestLag;
}

void LatencyCalibrator::cancel() {
    active_.store(false, std::memory_order_release);
    captureComplete_.store(false, std::memory_order_release);
}

} // namespace looping
