package com.looping.app.audio

/**
 * Thin Kotlin facade over the native Oboe engine.
 *
 * Holds the opaque native handle and forwards every call across JNI. All audio
 * work happens on the native real-time thread; these methods are non-blocking
 * (they enqueue lock-free commands) and safe to call from the main thread.
 */
class NativeAudioEngine {

    private var handle: Long = 0L
    val isInitialized: Boolean get() = handle != 0L

    fun init() {
        if (handle == 0L) handle = nativeCreate()
    }

    fun release() {
        if (handle != 0L) {
            nativeDestroy(handle)
            handle = 0L
        }
    }

    // Lifecycle / routing
    fun start(): Boolean = nativeStart(handle)
    fun stop() = nativeStop(handle)
    fun setInputDeviceId(id: Int) = nativeSetInputDeviceId(handle, id)
    fun setOutputDeviceId(id: Int) = nativeSetOutputDeviceId(handle, id)
    fun sampleRate(): Int = nativeSampleRate(handle)

    // Transport
    fun play() = nativePlay(handle)
    fun pause() = nativePause(handle)
    fun stopTransport() = nativeStopTransport(handle)
    fun seek(frame: Long) = nativeSeek(handle, frame)
    fun isPlaying(): Boolean = nativeIsPlaying(handle)
    fun playheadFrames(): Long = nativePlayhead(handle)

    // Tracks
    fun createTrack(): Int = nativeCreateTrack(handle)
    fun removeTrack(id: Int) = nativeRemoveTrack(handle, id)
    fun setVolume(id: Int, v: Float) = nativeSetVolume(handle, id, v)
    fun setPan(id: Int, p: Float) = nativeSetPan(handle, id, p)
    fun setMuted(id: Int, m: Boolean) = nativeSetMuted(handle, id, m)
    fun setSoloed(id: Int, s: Boolean) = nativeSetSoloed(handle, id, s)

    // Recording / overdub
    fun startRecording(): Int = nativeStartRecording(handle)
    fun stopRecording() = nativeStopRecording(handle)
    fun isRecording(): Boolean = nativeIsRecording(handle)

    // Metronome
    fun setMetronome(bpm: Double, beatsPerBar: Int, enabled: Boolean) =
        nativeSetMetronome(handle, bpm, beatsPerBar, enabled)

    // Looping (sound-on-sound)
    fun setLoopEnabled(enabled: Boolean) = nativeSetLoopEnabled(handle, enabled)
    fun setLoopLengthFrames(frames: Long) = nativeSetLoopLength(handle, frames)
    fun loopLengthFrames(): Long = nativeGetLoopLength(handle)
    fun isLoopEnabled(): Boolean = nativeIsLoopEnabled(handle)

    // Latency compensation
    fun setManualLatencyFrames(frames: Int) = nativeSetManualLatency(handle, frames)
    fun latencyFrames(): Int = nativeGetLatencyFrames(handle)
    fun estimateLatencyFrames(): Int = nativeEstimateLatency(handle)
    fun startCalibration() = nativeStartCalibration(handle)
    /** @return measured round-trip frames, or -1 while pending / on weak signal. */
    fun pollCalibration(): Int = nativePollCalibration(handle)

    // Waveform + export
    fun waveform(id: Int, out: FloatArray): Int = nativeGetWaveform(handle, id, out)
    fun trackLength(id: Int): Long = nativeTrackLength(handle, id)
    fun trackStart(id: Int): Long = nativeTrackStart(handle, id)
    fun exportStem(id: Int, path: String): Boolean = nativeExportStem(handle, id, path)
    fun exportMaster(path: String): Boolean = nativeExportMaster(handle, path)

    // --- native declarations (resolved in native-lib.cpp) ---
    private external fun nativeCreate(): Long
    private external fun nativeDestroy(h: Long)
    private external fun nativeStart(h: Long): Boolean
    private external fun nativeStop(h: Long)
    private external fun nativeSetInputDeviceId(h: Long, id: Int)
    private external fun nativeSetOutputDeviceId(h: Long, id: Int)
    private external fun nativeSampleRate(h: Long): Int
    private external fun nativePlay(h: Long)
    private external fun nativePause(h: Long)
    private external fun nativeStopTransport(h: Long)
    private external fun nativeSeek(h: Long, frame: Long)
    private external fun nativeIsPlaying(h: Long): Boolean
    private external fun nativePlayhead(h: Long): Long
    private external fun nativeCreateTrack(h: Long): Int
    private external fun nativeRemoveTrack(h: Long, id: Int)
    private external fun nativeSetVolume(h: Long, id: Int, v: Float)
    private external fun nativeSetPan(h: Long, id: Int, p: Float)
    private external fun nativeSetMuted(h: Long, id: Int, m: Boolean)
    private external fun nativeSetSoloed(h: Long, id: Int, s: Boolean)
    private external fun nativeStartRecording(h: Long): Int
    private external fun nativeStopRecording(h: Long)
    private external fun nativeIsRecording(h: Long): Boolean
    private external fun nativeSetMetronome(h: Long, bpm: Double, beats: Int, enabled: Boolean)
    private external fun nativeSetLoopEnabled(h: Long, enabled: Boolean)
    private external fun nativeSetLoopLength(h: Long, frames: Long)
    private external fun nativeGetLoopLength(h: Long): Long
    private external fun nativeIsLoopEnabled(h: Long): Boolean
    private external fun nativeSetManualLatency(h: Long, frames: Int)
    private external fun nativeGetLatencyFrames(h: Long): Int
    private external fun nativeEstimateLatency(h: Long): Int
    private external fun nativeStartCalibration(h: Long)
    private external fun nativePollCalibration(h: Long): Int
    private external fun nativeGetWaveform(h: Long, id: Int, out: FloatArray): Int
    private external fun nativeTrackLength(h: Long, id: Int): Long
    private external fun nativeTrackStart(h: Long, id: Int): Long
    private external fun nativeExportStem(h: Long, id: Int, path: String): Boolean
    private external fun nativeExportMaster(h: Long, path: String): Boolean

    companion object {
        init { System.loadLibrary("looping") }
    }
}
