#include "AudioEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <new>

#include "Log.h"
#include "WavIo.h"

namespace looping {

namespace {
// Per-track MAXIMUM length (the block spine is pre-sized to this). Memory is NOT
// committed up front — blocks are allocated lazily as audio is recorded, so a
// short take costs little. Overridable at build time (e.g. for tests) via
// -DLOOPING_TRACK_CAPACITY_SECONDS.
#ifndef LOOPING_TRACK_CAPACITY_SECONDS
#define LOOPING_TRACK_CAPACITY_SECONDS 600
#endif
constexpr int kTrackCapacitySeconds = LOOPING_TRACK_CAPACITY_SECONDS;

// Equal-power pan: pan in [-1, +1] -> (left, right) gain.
inline void panGains(float pan, float vol, float& l, float& r) {
    const float theta = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * (static_cast<float>(M_PI) / 4.0f);
    l = vol * std::cos(theta);
    r = vol * std::sin(theta);
}
} // namespace

AudioEngine::AudioEngine() {
    tracks_.reserve(kMaxTracks);
    inputScratch_.assign(kMaxFramesPerCallback, 0.0f);
    metronome_.configure(120.0, 4, sampleRate_);
}

AudioEngine::~AudioEngine() {
    stop();
}

// --------------------------------------------------------------------------
// Lifecycle
// --------------------------------------------------------------------------
bool AudioEngine::start() {
    if (outStream_) return true;       // already running
    if (!openStreams()) return false;
    startBlockPool();                  // begin pre-allocating audio blocks
    // Seed the compensation with the analytic estimate; the user can refine it
    // with the loopback calibration or a manual offset.
    latencyFrames_.store(estimateRoundTripFrames());
    LOGI("Engine started @ %d Hz, default latency %d frames",
         sampleRate_, latencyFrames_.load());
    return true;
}

void AudioEngine::stop() {
    closeStreams();   // joins the audio callback — tracks_ is now ours alone
    stopBlockPool();  // joins the pool worker and frees pooled blocks
    // The callback is stopped, so drain any commands it never consumed; without
    // this, Track allocations queued in pending AddTrack commands would leak.
    Command c;
    while (commands_.pop(c)) {
        if (c.type == CmdType::AddTrack) delete c.track;
    }
    reclaimRetired();
    // Compact away tombstoned tracks now that no callback can touch the vector.
    tracks_.erase(
        std::remove_if(tracks_.begin(), tracks_.end(),
                       [](const std::unique_ptr<Track>& t) { return !t || !t->active(); }),
        tracks_.end());
    trackCount_.store(static_cast<int32_t>(tracks_.size()), std::memory_order_release);
}

bool AudioEngine::openStreams() {
    using namespace oboe;

    // ---- OUTPUT (master clock, owns the callback) ----
    AudioStreamBuilder out;
    out.setDirection(Direction::Output)
       ->setPerformanceMode(PerformanceMode::LowLatency)
       ->setSharingMode(SharingMode::Exclusive)
       ->setFormat(AudioFormat::Float)
       ->setChannelCount(2)
       ->setUsage(Usage::Media)
       ->setDataCallback(this)
       ->setErrorCallback(this);
    if (requestedOutputDeviceId_ != kUnspecified) out.setDeviceId(requestedOutputDeviceId_);

    Result r = out.openStream(outStream_);
    if (r != Result::OK) {
        LOGE("Failed to open output stream: %s", convertToText(r));
        return false;
    }
    sampleRate_ = outStream_->getSampleRate();
    metronome_.configure(120.0, 4, sampleRate_);

    // Tighten the output buffer toward the lowest stable size.
    outStream_->setBufferSizeInFrames(outStream_->getFramesPerBurst() * 2);

    // ---- INPUT (drained non-blocking inside the output callback) ----
    AudioStreamBuilder in;
    in.setDirection(Direction::Input)
      ->setPerformanceMode(PerformanceMode::LowLatency)
      ->setSharingMode(SharingMode::Exclusive)
      ->setFormat(AudioFormat::Float)
      ->setChannelCount(1)
      ->setSampleRate(sampleRate_)               // match the master clock
      ->setSampleRateConversionQuality(SampleRateConversionQuality::Medium)
      ->setInputPreset(InputPreset::Unprocessed)  // no AGC/noise-suppression on the mic
      ->setErrorCallback(this);
    if (requestedInputDeviceId_ != kUnspecified) in.setDeviceId(requestedInputDeviceId_);

    r = in.openStream(inStream_);
    if (r != Result::OK) {
        LOGE("Failed to open input stream: %s", convertToText(r));
        outStream_->close();
        outStream_.reset();
        return false;
    }

    // Start input first so frames are buffering before the output pulls them.
    inStream_->requestStart();
    outStream_->requestStart();
    return true;
}

void AudioEngine::closeStreams() {
    if (outStream_) { outStream_->stop(); outStream_->close(); outStream_.reset(); }
    if (inStream_)  { inStream_->stop();  inStream_->close();  inStream_.reset();  }
    transportPlaying_.store(false);
    recording_.store(false);
    recordingTrack_ = nullptr;
}

void AudioEngine::onErrorAfterClose(oboe::AudioStream* /*stream*/, oboe::Result error) {
    // Triggered on USB unplug / Bluetooth route change / device disconnect.
    LOGW("Stream error after close (%s) — reopening", oboe::convertToText(error));
    closeStreams();
    openStreams();
}

// --------------------------------------------------------------------------
// Block pool (keeps allocation off the audio thread)
// --------------------------------------------------------------------------
void AudioEngine::startBlockPool() {
    if (poolRunning_.exchange(true)) return;   // already running
    poolThread_ = std::thread([this] {
        while (poolRunning_.load(std::memory_order_acquire)) {
            while (freeBlockCount_.load(std::memory_order_relaxed) < kBlockPoolWatermark) {
                auto* blk = new (std::nothrow) float[Track::kBlockFrames]();  // zeroed
                if (!blk) break;
                if (!freeBlocks_.push(blk)) { delete[] blk; break; }
                freeBlockCount_.fetch_add(1, std::memory_order_relaxed);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
}

void AudioEngine::stopBlockPool() {
    poolRunning_.store(false, std::memory_order_release);
    if (poolThread_.joinable()) poolThread_.join();
    // Worker is gone and the callback is already stopped, so draining is safe.
    float* b = nullptr;
    while (freeBlocks_.pop(b)) delete[] b;
    while (retiredBlocks_.pop(b)) delete[] b;
    freeBlockCount_.store(0, std::memory_order_relaxed);
}

float* AudioEngine::popFreeBlock() {
    float* b = nullptr;
    if (freeBlocks_.pop(b)) {
        freeBlockCount_.fetch_sub(1, std::memory_order_relaxed);
        return b;
    }
    return nullptr;   // pool underrun (background worker fell behind)
}

void AudioEngine::provisionRecordingTrack(int32_t framesToWrite) {
    if (!recording_.load(std::memory_order_relaxed) || !recordingTrack_) return;
    Track* t = recordingTrack_;
    // Linear: enough to cover the frames we're about to append. Loop: the whole
    // cycle (installed progressively over the next few callbacks).
    const size_t wanted = t->isLoop()
        ? static_cast<size_t>(t->loopLen())
        : t->length() + static_cast<size_t>(framesToWrite);

    int budget = kProvisionBudgetPerCallback;
    while (t->needsBlockFor(wanted) && budget-- > 0) {
        float* blk = popFreeBlock();
        if (!blk) break;                                    // underrun: try next callback
        if (!t->installBlock(blk)) { retiredBlocks_.push(blk); break; }  // track full
    }
}

// --------------------------------------------------------------------------
// Command queue (UI -> audio thread)
// --------------------------------------------------------------------------
Track* AudioEngine::findTrack(int32_t id) const {
    // Iterate only the published, pointer-stable prefix. Safe to call from the
    // UI thread (setters/getters) concurrently with the audio thread's append.
    const int32_t n = trackCount_.load(std::memory_order_acquire);
    for (int32_t i = 0; i < n; ++i) {
        const Track* t = tracks_[i].get();
        if (t && t->active() && t->id() == id) return tracks_[i].get();
    }
    return nullptr;
}

void AudioEngine::drainCommands() {
    Command c;
    while (commands_.pop(c)) {
        switch (c.type) {
            case CmdType::AddTrack:
                if (tracks_.size() < kMaxTracks) {
                    tracks_.emplace_back(std::unique_ptr<Track>(c.track));
                    // Publish AFTER the element is fully constructed.
                    trackCount_.store(static_cast<int32_t>(tracks_.size()),
                                      std::memory_order_release);
                } else {
                    retired_.push(c.track);   // over lifetime capacity: free it
                }
                break;
            case CmdType::RemoveTrack: {
                // Tombstone only — never erase (keeps pointers stable for
                // concurrent UI readers). Memory is reclaimed in stop().
                Track* t = findTrack(c.id);
                if (t) {
                    if (recordingTrack_ == t) {
                        recordingTrack_ = nullptr;
                        recording_.store(false);
                    }
                    t->setActive(false);
                }
                break;
            }
            case CmdType::StartRecord: {
                Track* t = findTrack(c.id);
                if (t) {
                    const int64_t L = loopLengthFrames_.load();
                    if (loopEnabled_.load() && L > 0) {
                        // Sound-on-sound: a loop-resident take. Mic frames are
                        // written wrapped (modulo L) with latency compensation
                        // baked into the write index in onAudioReady().
                        t->beginLoopRecording(0, L);
                    } else {
                        // Linear take. Latency compensation = place it earlier
                        // by the round-trip latency so it aligns with the backing.
                        t->beginRecording(playhead_.load(std::memory_order_relaxed)
                                          - latencyFrames_.load());
                    }
                    recordingTrack_ = t;
                    recording_.store(true);
                    transportPlaying_.store(true);
                }
                break;
            }
            case CmdType::StopRecord:
                // If looping is armed but no length is set yet, the first linear
                // take defines the loop length (classic looper behaviour).
                if (recordingTrack_ && !recordingTrack_->isLoop() &&
                    loopEnabled_.load() && loopLengthFrames_.load() == 0) {
                    loopLengthFrames_.store(static_cast<int64_t>(recordingTrack_->length()));
                }
                recording_.store(false);
                recordingTrack_ = nullptr;
                break;
            case CmdType::Play:
                transportPlaying_.store(true);
                break;
            case CmdType::Pause:
                transportPlaying_.store(false);
                break;
            case CmdType::Seek:
                playhead_.store(c.frame, std::memory_order_relaxed);
                break;
        }
    }
}

void AudioEngine::reclaimRetired() {
    Track* t = nullptr;
    while (retired_.pop(t)) delete t;
}

// --------------------------------------------------------------------------
// Audio callback (REAL-TIME — no locks, no allocation, no syscalls)
// --------------------------------------------------------------------------
oboe::DataCallbackResult AudioEngine::onAudioReady(oboe::AudioStream* /*stream*/,
                                                   void* audioData,
                                                   int32_t numFrames) {
    auto* out = static_cast<float*>(audioData);
    const int32_t frames = std::min(numFrames, kMaxFramesPerCallback);
    std::memset(out, 0, sizeof(float) * static_cast<size_t>(numFrames) * 2);

    drainCommands();

    // Always drain the input stream (non-blocking) so it never overflows.
    int32_t framesRead = 0;
    if (inStream_) {
        auto res = inStream_->read(inputScratch_.data(), frames, 0);
        if (res) framesRead = res.value();
    }

    const int64_t ph = playhead_.load(std::memory_order_relaxed);
    const bool playing = transportPlaying_.load(std::memory_order_relaxed);
    const int64_t loopLen = loopLengthFrames_.load(std::memory_order_relaxed);
    const bool loop = loopEnabled_.load(std::memory_order_relaxed) && loopLen > 0;

    const int32_t nTracks = trackCount_.load(std::memory_order_acquire);

    if (playing) {
        // ---- mix all timeline tracks into the stereo output ----
        bool anySolo = false;
        for (int32_t ti = 0; ti < nTracks; ++ti) {
            const Track* t = tracks_[ti].get();
            if (t && t->active() && t->soloed()) { anySolo = true; break; }
        }

        for (int32_t ti = 0; ti < nTracks; ++ti) {
            Track* t = tracks_[ti].get();
            if (!t || !t->active() || t->muted()) continue;
            if (anySolo && !t->soloed()) continue;

            float lg, rg;
            panGains(t->pan(), t->volume(), lg, rg);
            const int64_t start = t->startFrame();
            const int64_t len = static_cast<int64_t>(t->length());

            for (int32_t i = 0; i < frames; ++i) {
                // In loop mode every track repeats within the loop window, so a
                // take shorter than the loop sounds only in its slice each cycle.
                int64_t local = (ph + i) - start;
                if (loop) local = ((local % loopLen) + loopLen) % loopLen;
                if (local < 0 || local >= len) continue;
                const float s = t->sampleAt(static_cast<size_t>(local));
                out[i * 2]     += s * lg;
                out[i * 2 + 1] += s * rg;
            }
        }
        metronome_.render(out, frames, ph);
    }

    // ---- overdub capture: ONLY the live mic, no internal bleed ----
    // (We mix into `out` above; we record from inputScratch_ below. They never
    //  cross, so Track N never captures Tracks 1..N-1.)
    // Make sure the take has backing blocks before writing — installs only
    // (allocation happened on the pool worker), so the callback stays lock-free.
    provisionRecordingTrack(framesRead);
    if (recording_.load(std::memory_order_relaxed) && recordingTrack_) {
        if (recordingTrack_->isLoop()) {
            // Wrapped, latency-compensated write into the loop window.
            const int64_t L = recordingTrack_->loopLen();
            const int64_t base = (((ph - latencyFrames_.load()) % L) + L) % L;
            for (int32_t i = 0; i < framesRead; ++i) {
                recordingTrack_->writeFrameAt(static_cast<size_t>((base + i) % L), inputScratch_[i]);
            }
        } else {
            for (int32_t i = 0; i < framesRead; ++i) {
                if (!recordingTrack_->pushFrame(inputScratch_[i])) break;  // capacity hit
            }
        }
    }

    // ---- loopback latency probe (only while calibrating) ----
    if (calibrator_.active()) {
        calibrator_.emitProbe(out, frames);
        calibrator_.captureInput(inputScratch_.data(), framesRead);
    }

    if (playing) {
        int64_t next = ph + frames;
        if (loop) next %= loopLen;     // wrap the playhead at the loop boundary
        playhead_.store(next, std::memory_order_relaxed);
    }
    return oboe::DataCallbackResult::Continue;
}

// --------------------------------------------------------------------------
// Transport
// --------------------------------------------------------------------------
void AudioEngine::play()  { commands_.push({CmdType::Play,  0, nullptr, 0}); }
void AudioEngine::pause() { commands_.push({CmdType::Pause, 0, nullptr, 0}); }
void AudioEngine::stopTransport() {
    commands_.push({CmdType::Pause, 0, nullptr, 0});
    commands_.push({CmdType::Seek,  0, nullptr, 0});
}
void AudioEngine::seek(int64_t frame) {
    commands_.push({CmdType::Seek, 0, nullptr, frame});
}

// --------------------------------------------------------------------------
// Tracks
// --------------------------------------------------------------------------
int32_t AudioEngine::createTrack() {
    const int32_t id = nextTrackId_.fetch_add(1);
    // Max length the track can ever reach (sizes the cheap pointer spine only;
    // the audio blocks themselves are allocated lazily while recording).
    const size_t maxFrames = static_cast<size_t>(kTrackCapacitySeconds) * sampleRate_;
    auto* t = new Track(id, maxFrames);   // spine allocation on the UI thread
    if (!commands_.push({CmdType::AddTrack, id, t, 0})) {
        delete t;
        return -1;
    }
    reclaimRetired();
    return id;
}

void AudioEngine::removeTrack(int32_t id) {
    commands_.push({CmdType::RemoveTrack, id, nullptr, 0});
    reclaimRetired();
}

void AudioEngine::setTrackVolume(int32_t id, float v) { if (auto* t = findTrack(id)) t->setVolume(v); }
void AudioEngine::setTrackPan(int32_t id, float p)    { if (auto* t = findTrack(id)) t->setPan(p); }
void AudioEngine::setTrackMuted(int32_t id, bool m)   { if (auto* t = findTrack(id)) t->setMuted(m); }
void AudioEngine::setTrackSoloed(int32_t id, bool s)  { if (auto* t = findTrack(id)) t->setSoloed(s); }

// NOTE: findTrack() is also touched here from the UI thread. The vector is only
// structurally mutated on the audio thread, and scalar setters are atomic, so a
// concurrent read of an element pointer is safe; the worst case during the exact
// instant of an add/remove is a setter applied to nothing.

// --------------------------------------------------------------------------
// Recording / overdub
// --------------------------------------------------------------------------
int32_t AudioEngine::startRecording() {
    const int32_t id = createTrack();
    if (id < 0) return -1;
    commands_.push({CmdType::StartRecord, id, nullptr, 0});
    return id;
}

void AudioEngine::stopRecording() {
    commands_.push({CmdType::StopRecord, 0, nullptr, 0});
}

// --------------------------------------------------------------------------
// Metronome
// --------------------------------------------------------------------------
void AudioEngine::setMetronome(double bpm, int beatsPerBar, bool enabled) {
    metronome_.configure(bpm, beatsPerBar, sampleRate_);
    metronome_.setEnabled(enabled);
}

// --------------------------------------------------------------------------
// Looping (sound-on-sound)
// --------------------------------------------------------------------------
void AudioEngine::setLoopEnabled(bool enabled) {
    loopEnabled_.store(enabled);
    if (enabled) seek(0);            // start the cycle from the top
}

void AudioEngine::setLoopLengthFrames(int64_t frames) {
    if (frames < 0) frames = 0;
    // A loop can be at most one track-buffer long, so a loop take can hold a
    // full cycle (keeps the global loop length and per-track length consistent).
    const int64_t maxFrames = static_cast<int64_t>(kTrackCapacitySeconds) * sampleRate_;
    if (frames > maxFrames) frames = maxFrames;
    loopLengthFrames_.store(frames);
}

// --------------------------------------------------------------------------
// Latency
// --------------------------------------------------------------------------
int32_t AudioEngine::estimateRoundTripFrames() {
    auto latMs = [](const std::shared_ptr<oboe::AudioStream>& s) -> double {
        if (!s) return 0.0;
        auto r = s->calculateLatencyMillis();
        if (r) return r.value();
        // Fallback when timestamps are unavailable: buffer + one burst.
        return 1000.0 * (s->getBufferSizeInFrames() + s->getFramesPerBurst())
               / static_cast<double>(s->getSampleRate());
    };
    const double totalMs = latMs(outStream_) + latMs(inStream_);
    return static_cast<int32_t>(std::lround(totalMs / 1000.0 * sampleRate_));
}

void AudioEngine::startLatencyCalibration() {
    pause();                       // silence the timeline so the probe is clean
    calibrator_.start(sampleRate_);
}

int32_t AudioEngine::pollCalibrationResult() {
    const int32_t f = calibrator_.computeResultFrames();
    if (f >= 0) latencyFrames_.store(f);
    return f;
}

// --------------------------------------------------------------------------
// Waveform + export
// --------------------------------------------------------------------------
int32_t AudioEngine::getTrackWaveform(int32_t id, float* outPeaks, int32_t maxPeaks) {
    Track* t = findTrack(id);
    if (!t || maxPeaks <= 0) return 0;
    const int64_t len = static_cast<int64_t>(t->length());
    if (len <= 0) return 0;

    const int32_t buckets = static_cast<int32_t>(std::min<int64_t>(maxPeaks, len));
    const int64_t per = std::max<int64_t>(1, len / buckets);
    for (int32_t b = 0; b < buckets; ++b) {
        float peak = 0.0f;
        const int64_t s = b * per;
        const int64_t e = std::min<int64_t>(s + per, len);
        for (int64_t i = s; i < e; ++i) peak = std::max(peak, std::fabs(t->sampleAt(i)));
        outPeaks[b] = peak;
    }
    return buckets;
}

int64_t AudioEngine::trackLengthFrames(int32_t id) const {
    Track* t = findTrack(id);
    return t ? static_cast<int64_t>(t->length()) : 0;
}

int64_t AudioEngine::trackStartFrame(int32_t id) const {
    Track* t = findTrack(id);
    return t ? t->startFrame() : 0;
}

bool AudioEngine::exportStem(int32_t id, const std::string& path) {
    Track* t = findTrack(id);
    if (!t) return false;
    const int64_t len = static_cast<int64_t>(t->length());
    const int64_t lead = std::max<int64_t>(0, t->startFrame());   // keep timeline alignment

    std::vector<float> mono(static_cast<size_t>(lead + len), 0.0f);
    for (int64_t i = 0; i < len; ++i) mono[static_cast<size_t>(lead + i)] = t->sampleAt(i);
    return WavIo::writePcm16(path, mono.data(), lead + len, 1, sampleRate_);
}

bool AudioEngine::exportMaster(const std::string& path) {
    // Determine song length from the furthest-reaching active track.
    const int32_t n = trackCount_.load(std::memory_order_acquire);
    int64_t songLen = 0;
    bool anySolo = false;
    for (int32_t i = 0; i < n; ++i) {
        const Track* t = tracks_[i].get();
        if (t && t->active() && t->soloed()) { anySolo = true; break; }
    }
    for (int32_t i = 0; i < n; ++i) {
        const Track* t = tracks_[i].get();
        if (!t || !t->active()) continue;
        songLen = std::max(songLen, t->startFrame() + static_cast<int64_t>(t->length()));
    }
    if (songLen <= 0) return false;

    std::vector<float> mix(static_cast<size_t>(songLen) * 2, 0.0f);
    for (int32_t i = 0; i < n; ++i) {
        Track* t = tracks_[i].get();
        if (!t || !t->active() || t->muted()) continue;
        if (anySolo && !t->soloed()) continue;
        float lg, rg; panGains(t->pan(), t->volume(), lg, rg);
        const int64_t start = t->startFrame();
        const int64_t len = static_cast<int64_t>(t->length());
        for (int64_t i = 0; i < len; ++i) {
            const int64_t g = start + i;
            if (g < 0 || g >= songLen) continue;
            const float s = t->sampleAt(i);
            mix[static_cast<size_t>(g) * 2]     += s * lg;
            mix[static_cast<size_t>(g) * 2 + 1] += s * rg;
        }
    }
    return WavIo::writePcm16(path, mix.data(), songLen, 2, sampleRate_);
}

} // namespace looping
