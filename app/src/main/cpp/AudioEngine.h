#pragma once

#include <oboe/Oboe.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "LatencyCalibrator.h"
#include "LockFreeQueue.h"
#include "Metronome.h"
#include "Track.h"

namespace looping {

/**
 * The full-duplex, low-latency multitrack engine.
 *
 * Architecture
 * ------------
 *  - One Oboe OUTPUT stream owns the data callback and is the master clock.
 *  - One Oboe INPUT stream is drained (non-blocking) from inside that callback,
 *    giving us a single, jitter-free audio thread (Oboe's recommended
 *    "FullDuplexStream" pattern). Two independent callbacks would race.
 *  - The audio thread owns the Track vector. The UI thread communicates ONLY
 *    through a lock-free command queue; freed Track memory is handed back
 *    through a retire queue so the callback never allocates, frees, or locks.
 *
 * Latency compensation
 * --------------------
 *  Newly recorded audio is shifted earlier on the timeline by the measured
 *  round-trip latency so overdubs line up with the backing tracks. See
 *  startRecordingCmd handling in AudioEngine.cpp and the README for the math.
 */
class AudioEngine : public oboe::AudioStreamDataCallback,
                    public oboe::AudioStreamErrorCallback {
public:
    AudioEngine();
    ~AudioEngine() override;

    // Lifecycle ------------------------------------------------------------
    bool start();   // open + start both streams
    void stop();    // stop + close both streams

    // Device routing (deviceId from Android AudioManager; 0 = system default).
    void setInputDeviceId(int32_t id)  { requestedInputDeviceId_ = id; }
    void setOutputDeviceId(int32_t id) { requestedOutputDeviceId_ = id; }

    // Transport ------------------------------------------------------------
    void play();
    void pause();
    void stopTransport();              // pause + rewind to 0
    void seek(int64_t frame);
    bool isPlaying() const  { return transportPlaying_.load(); }
    int64_t playheadFrames() const { return playhead_.load(); }

    // Tracks ---------------------------------------------------------------
    int32_t createTrack();             // allocate + enqueue; returns new track id
    void removeTrack(int32_t id);
    void setTrackVolume(int32_t id, float v);
    void setTrackPan(int32_t id, float p);
    void setTrackMuted(int32_t id, bool m);
    void setTrackSoloed(int32_t id, bool s);

    // Recording / overdub --------------------------------------------------
    // Creates a fresh track, arms it, and starts the transport so existing
    // tracks play while the new one captures mic-only input. Returns track id.
    int32_t startRecording();
    void stopRecording();
    bool isRecording() const { return recording_.load(); }

    // Metronome ------------------------------------------------------------
    void setMetronome(double bpm, int beatsPerBar, bool enabled);

    // Looping (sound-on-sound) --------------------------------------------
    void setLoopEnabled(bool enabled);
    void setLoopLengthFrames(int64_t frames);
    bool loopEnabled() const { return loopEnabled_.load(); }
    int64_t loopLengthFrames() const { return loopLengthFrames_.load(); }

    // Latency --------------------------------------------------------------
    void setManualLatencyFrames(int32_t frames) { latencyFrames_.store(frames); }
    int32_t latencyFrames() const { return latencyFrames_.load(); }
    int32_t sampleRate() const { return sampleRate_; }
    int32_t estimateRoundTripFrames();     // analytic, from Oboe-reported latencies
    void startLatencyCalibration();         // empirical loopback probe
    bool isCalibrating() const { return calibrator_.active(); }
    // Polled by UI; returns measured frames and applies them, or -1 if pending/failed.
    int32_t pollCalibrationResult();

    // Waveform / export ----------------------------------------------------
    // Copies a downsampled magnitude envelope of a track into `outPeaks`.
    int32_t getTrackWaveform(int32_t id, float* outPeaks, int32_t maxPeaks);
    int64_t trackLengthFrames(int32_t id) const;
    int64_t trackStartFrame(int32_t id) const;
    bool exportStem(int32_t id, const std::string& path);
    bool exportMaster(const std::string& path);   // mixdown of active tracks

    // oboe::AudioStreamDataCallback
    oboe::DataCallbackResult onAudioReady(oboe::AudioStream* stream,
                                          void* audioData,
                                          int32_t numFrames) override;
    // oboe::AudioStreamErrorCallback
    void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;

private:
    // --- Command plumbing (UI -> audio thread) ---
    enum class CmdType { AddTrack, RemoveTrack, StartRecord, StopRecord,
                         Play, Pause, Seek };
    struct Command {
        CmdType type = CmdType::Play;
        int32_t id = 0;
        Track*  track = nullptr;
        int64_t frame = 0;
    };

    void drainCommands();                     // audio thread
    Track* findTrack(int32_t id) const;       // audio thread
    void reclaimRetired();                    // UI thread: free removed tracks
    bool openStreams();
    void closeStreams();

    // Block pool: a background worker keeps a queue of pre-allocated, zeroed
    // audio blocks topped up; the audio thread only pops ready blocks and
    // installs them into the recording track, so it never allocates. Memory
    // therefore scales with what is actually recorded.
    void startBlockPool();
    void stopBlockPool();                      // joins worker, frees pool
    float* popFreeBlock();                     // audio thread
    void provisionRecordingTrack(int32_t framesToWrite);  // audio thread

    // Streams
    std::shared_ptr<oboe::AudioStream> outStream_;
    std::shared_ptr<oboe::AudioStream> inStream_;
    int32_t sampleRate_ = 48000;
    int32_t requestedInputDeviceId_  = oboe::kUnspecified;
    int32_t requestedOutputDeviceId_ = oboe::kUnspecified;

    // Tracks. The audio thread only ever APPENDS (capacity reserved, so the
    // storage never moves and existing elements are pointer-stable). Removal
    // tombstones a track (Track::setActive(false)); the slot and its memory are
    // not reclaimed until stop(), when the callback is quiesced. `trackCount_`
    // is published with release so UI-thread readers can iterate [0,count)
    // race-free against the audio thread's append.
    std::vector<std::unique_ptr<Track>> tracks_;
    std::atomic<int32_t> trackCount_{0};
    std::atomic<int32_t> nextTrackId_{1};

    // Transport / record state (read on audio thread)
    std::atomic<bool>    transportPlaying_{false};
    std::atomic<bool>    recording_{false};
    std::atomic<int64_t> playhead_{0};
    Track*               recordingTrack_ = nullptr;   // audio thread only
    int32_t              pendingRecordId_ = 0;

    std::atomic<int32_t> latencyFrames_{0};

    // Sound-on-sound loop state (read on audio thread)
    std::atomic<bool>    loopEnabled_{false};
    std::atomic<int64_t> loopLengthFrames_{0};

    Metronome metronome_;
    LatencyCalibrator calibrator_;

    // Lock-free queues
    LockFreeQueue<Command, 1024> commands_;
    LockFreeQueue<Track*, 1024>  retired_;

    // Block pool
    LockFreeQueue<float*, 1024>  freeBlocks_;       // worker -> audio
    LockFreeQueue<float*, 1024>  retiredBlocks_;    // audio -> reclaim (spine full)
    std::atomic<int32_t>         freeBlockCount_{0};
    std::thread                  poolThread_;
    std::atomic<bool>            poolRunning_{false};

    // Audio-thread scratch (mono input), sized once.
    std::vector<float> inputScratch_;

    static constexpr size_t kMaxTracks = 512;          // reserve to avoid realloc
    static constexpr int32_t kMaxFramesPerCallback = 16384;
    static constexpr int32_t kBlockPoolWatermark = 24;          // ~33 s ready ahead
    static constexpr int32_t kProvisionBudgetPerCallback = 32;  // installs / callback
};

} // namespace looping
