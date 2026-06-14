#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace looping {

/**
 * A single mono audio track placed on a shared global timeline.
 *
 * Sample storage is mono PCM float [-1, 1]. Stereo placement (pan) and gain are
 * applied at mix time so that the same recording can be re-panned without
 * touching the stored audio.
 *
 * Threading contract:
 *   - The control scalars (volume/pan/muted/soloed/startFrame) are std::atomic
 *     and may be written from the UI thread while the audio thread reads them.
 *   - `samples` is sized once (reserve) on creation so the audio thread never
 *     allocates. While recording, ONLY the audio thread appends, advancing
 *     `length`. The UI thread reads `length`/`samples` for waveform rendering
 *     after recording has stopped.
 */
class Track {
public:
    Track(int32_t id, size_t capacityFrames)
            : id_(id) {
        samples_.assign(capacityFrames, 0.0f);
    }

    int32_t id() const { return id_; }

    // --- Mixer-facing accessors (read on the audio thread) ---
    float    volume()  const { return volume_.load(std::memory_order_relaxed); }
    float    pan()     const { return pan_.load(std::memory_order_relaxed); }
    bool     muted()   const { return muted_.load(std::memory_order_relaxed); }
    bool     soloed()  const { return soloed_.load(std::memory_order_relaxed); }
    int64_t  startFrame() const { return startFrame_.load(std::memory_order_relaxed); }
    size_t   length()  const { return length_.load(std::memory_order_acquire); }
    size_t   capacity() const { return samples_.size(); }
    int64_t  loopLen() const { return loopLen_.load(std::memory_order_relaxed); }
    bool     isLoop()  const { return loopLen_.load(std::memory_order_relaxed) > 0; }
    bool     active()  const { return active_.load(std::memory_order_acquire); }
    void     setActive(bool a) { active_.store(a, std::memory_order_release); }

    const float* data() const { return samples_.data(); }
    float        sampleAt(size_t i) const { return samples_[i]; }

    // --- Control mutators (written on the UI thread) ---
    void setVolume(float v) { volume_.store(v, std::memory_order_relaxed); }
    void setPan(float p)    { pan_.store(p, std::memory_order_relaxed); }
    void setMuted(bool m)   { muted_.store(m, std::memory_order_relaxed); }
    void setSoloed(bool s)  { soloed_.store(s, std::memory_order_relaxed); }
    void setStartFrame(int64_t f) { startFrame_.store(f, std::memory_order_relaxed); }

    // --- Recording (audio thread only) ---
    // Reset the write cursor and place the track on the timeline.
    void beginRecording(int64_t startFrame) {
        startFrame_.store(startFrame, std::memory_order_relaxed);
        length_.store(0, std::memory_order_release);
    }

    // Append one captured mono frame. Returns false if capacity is exhausted.
    bool pushFrame(float mono) {
        const size_t n = length_.load(std::memory_order_relaxed);
        if (n >= samples_.size()) return false;
        samples_[n] = mono;
        length_.store(n + 1, std::memory_order_release);
        return true;
    }

    // --- Sound-on-sound (loop-resident) recording ---
    // The buffer is already zero-filled (constructor), so the take wraps inside
    // a fixed loop window; un-punched regions stay silent. length is fixed to
    // the loop length so the track always plays the full cycle.
    void beginLoopRecording(int64_t startFrame, int64_t loopLen) {
        // Never let the playable length exceed the allocated buffer, or readers
        // (mixer/waveform/export) would run past the end. Frames beyond capacity
        // are simply not held.
        const int64_t cap = static_cast<int64_t>(samples_.size());
        if (loopLen > cap) loopLen = cap;
        if (loopLen < 0) loopLen = 0;
        startFrame_.store(startFrame, std::memory_order_relaxed);
        loopLen_.store(loopLen, std::memory_order_relaxed);
        length_.store(static_cast<size_t>(loopLen), std::memory_order_release);
    }

    // Write one frame at an absolute (already wrapped) index. Loop-record only.
    void writeFrameAt(size_t idx, float mono) {
        if (idx < samples_.size()) samples_[idx] = mono;
    }

private:
    const int32_t id_;

    std::atomic<float>   volume_{1.0f};
    std::atomic<float>   pan_{0.0f};       // -1 = hard left, +1 = hard right
    std::atomic<bool>    muted_{false};
    std::atomic<bool>    soloed_{false};
    std::atomic<int64_t> startFrame_{0};   // global timeline frame where playback begins
    std::atomic<size_t>  length_{0};       // number of valid frames in samples_
    std::atomic<int64_t> loopLen_{0};      // >0 => loop-resident (sound-on-sound)
    std::atomic<bool>    active_{true};    // false => tombstoned (skipped in mix)

    std::vector<float>   samples_;         // mono PCM, pre-allocated to capacity
};

} // namespace looping
