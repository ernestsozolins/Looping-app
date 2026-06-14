#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace looping {

/**
 * A single mono audio track placed on a shared global timeline.
 *
 * Storage is SEGMENTED into fixed-size blocks so memory scales with the audio
 * actually recorded rather than a per-track ceiling. The block "spine"
 * (a vector of pointers) is pre-sized once on construction to the maximum track
 * length, but the blocks themselves are installed lazily while recording. The
 * audio thread must never allocate, so it only ever *installs* pointers to
 * blocks that a background pool already allocated (see AudioEngine's block pool).
 *
 * Threading contract:
 *   - Control scalars (volume/pan/muted/soloed/startFrame) are atomic; the UI
 *     thread writes them while the audio thread reads them.
 *   - Blocks are installed and frames written ONLY by the audio thread. New
 *     blocks become visible via the release store of `installedBlocks_`; readers
 *     (mixer / UI waveform) use the matching acquire load, so a sample is only
 *     read once its backing block is published.
 *   - Blocks are freed in the destructor, which runs on a non-audio thread once
 *     the engine is stopped (tracks are never destroyed under a live callback).
 */
class Track {
public:
    // ~1.37 s @ 48 kHz. Power of two so block/offset are a shift and a mask.
    static constexpr size_t kBlockShift = 16;
    static constexpr size_t kBlockFrames = size_t(1) << kBlockShift;   // 65536
    static constexpr size_t kBlockMask = kBlockFrames - 1;

    Track(int32_t id, size_t maxFrames) : id_(id) {
        const size_t maxBlocks = (maxFrames + kBlockFrames - 1) >> kBlockShift;
        blocks_.assign(maxBlocks ? maxBlocks : 1, nullptr);
    }

    ~Track() {
        for (float* b : blocks_) delete[] b;
    }

    Track(const Track&) = delete;
    Track& operator=(const Track&) = delete;

    int32_t id() const { return id_; }

    // --- Mixer-facing accessors (read on the audio thread) ---
    float    volume()  const { return volume_.load(std::memory_order_relaxed); }
    float    pan()     const { return pan_.load(std::memory_order_relaxed); }
    bool     muted()   const { return muted_.load(std::memory_order_relaxed); }
    bool     soloed()  const { return soloed_.load(std::memory_order_relaxed); }
    int64_t  startFrame() const { return startFrame_.load(std::memory_order_relaxed); }
    size_t   length()  const { return length_.load(std::memory_order_acquire); }
    int64_t  loopLen() const { return loopLen_.load(std::memory_order_relaxed); }
    bool     isLoop()  const { return loopLen_.load(std::memory_order_relaxed) > 0; }
    bool     active()  const { return active_.load(std::memory_order_acquire); }
    void     setActive(bool a) { active_.store(a, std::memory_order_release); }

    // Maximum frames the spine can ever hold (memory ceiling, not committed).
    size_t   capacityFrames() const { return blocks_.size() << kBlockShift; }
    // Frames currently backed by an installed block.
    size_t   installedFrames() const {
        return installedBlocks_.load(std::memory_order_acquire) << kBlockShift;
    }

    // Read a sample at an absolute frame index. Returns 0 if that frame isn't
    // backed by a block yet (un-recorded / not-yet-provisioned) — never reads
    // out of bounds.
    float sampleAt(size_t i) const {
        if (i >= installedFrames()) return 0.0f;
        return blocks_[i >> kBlockShift][i & kBlockMask];
    }

    // --- Control mutators (written on the UI thread) ---
    void setVolume(float v) { volume_.store(v, std::memory_order_relaxed); }
    void setPan(float p)    { pan_.store(p, std::memory_order_relaxed); }
    void setMuted(bool m)   { muted_.store(m, std::memory_order_relaxed); }
    void setSoloed(bool s)  { soloed_.store(s, std::memory_order_relaxed); }
    void setStartFrame(int64_t f) { startFrame_.store(f, std::memory_order_relaxed); }

    // --- Block provisioning (audio thread only) ---
    // How many more frames the engine should provision before writing up to
    // `wanted` absolute frames. The engine pops blocks from the pool and calls
    // installBlock() until installedFrames() covers what it is about to write.
    bool needsBlockFor(size_t wanted) const { return wanted > installedFrames(); }

    // Install one pool-allocated, zeroed block at the next free spine slot.
    // Returns false if the spine is full (track at its maximum length).
    bool installBlock(float* block) {
        const size_t n = installedBlocks_.load(std::memory_order_relaxed);
        if (n >= blocks_.size()) return false;
        blocks_[n] = block;
        installedBlocks_.store(n + 1, std::memory_order_release);
        return true;
    }

    // --- Recording (audio thread only) ---
    void beginRecording(int64_t startFrame) {
        startFrame_.store(startFrame, std::memory_order_relaxed);
        loopLen_.store(0, std::memory_order_relaxed);
        length_.store(0, std::memory_order_release);
    }

    // Append one captured mono frame. Returns false if the next frame isn't
    // backed yet (engine must install more blocks first) or the track is full.
    bool pushFrame(float mono) {
        const size_t n = length_.load(std::memory_order_relaxed);
        if (n >= installedFrames()) return false;
        blocks_[n >> kBlockShift][n & kBlockMask] = mono;
        length_.store(n + 1, std::memory_order_release);
        return true;
    }

    // --- Sound-on-sound (loop-resident) recording ---
    // Blocks are zeroed on allocation, so the take wraps inside a fixed loop
    // window and un-punched regions stay silent. length is fixed to the loop
    // length so the track always plays the full cycle.
    void beginLoopRecording(int64_t startFrame, int64_t loopLen) {
        const int64_t cap = static_cast<int64_t>(capacityFrames());
        if (loopLen > cap) loopLen = cap;
        if (loopLen < 0) loopLen = 0;
        startFrame_.store(startFrame, std::memory_order_relaxed);
        loopLen_.store(loopLen, std::memory_order_relaxed);
        length_.store(static_cast<size_t>(loopLen), std::memory_order_release);
    }

    // Write one frame at an absolute (already wrapped) index. Drops the frame if
    // its block isn't installed yet. Loop-record only.
    void writeFrameAt(size_t idx, float mono) {
        if (idx < installedFrames()) blocks_[idx >> kBlockShift][idx & kBlockMask] = mono;
    }

private:
    const int32_t id_;

    std::atomic<float>   volume_{1.0f};
    std::atomic<float>   pan_{0.0f};       // -1 = hard left, +1 = hard right
    std::atomic<bool>    muted_{false};
    std::atomic<bool>    soloed_{false};
    std::atomic<int64_t> startFrame_{0};   // global timeline frame where playback begins
    std::atomic<size_t>  length_{0};       // number of valid frames
    std::atomic<int64_t> loopLen_{0};      // >0 => loop-resident (sound-on-sound)
    std::atomic<bool>    active_{true};    // false => tombstoned (skipped in mix)

    std::vector<float*>  blocks_;          // spine; pre-sized, blocks installed lazily
    std::atomic<size_t>  installedBlocks_{0};
};

} // namespace looping
