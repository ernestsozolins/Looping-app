package com.looping.app.model

/** Immutable snapshot of one track for Compose. */
data class TrackUiState(
    val id: Int,
    val name: String,
    val volume: Float = 1.0f,
    val pan: Float = 0.0f,            // -1 left .. +1 right
    val muted: Boolean = false,
    val soloed: Boolean = false,
    val startFrame: Long = 0L,
    val lengthFrames: Long = 0L,
    val waveform: FloatArray = FloatArray(0)
) {
    // Arrays break the generated data-class equals/hashCode; compare by identity
    // of the meaningful fields plus waveform contents.
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is TrackUiState) return false
        return id == other.id && volume == other.volume && pan == other.pan &&
                muted == other.muted && soloed == other.soloed &&
                startFrame == other.startFrame && lengthFrames == other.lengthFrames &&
                waveform.contentEquals(other.waveform)
    }

    override fun hashCode(): Int {
        var r = id
        r = 31 * r + volume.hashCode()
        r = 31 * r + pan.hashCode()
        r = 31 * r + muted.hashCode()
        r = 31 * r + soloed.hashCode()
        r = 31 * r + startFrame.hashCode()
        r = 31 * r + lengthFrames.hashCode()
        r = 31 * r + waveform.contentHashCode()
        return r
    }
}

enum class CalibrationState { IDLE, RUNNING, DONE, FAILED }

/** Top-level UI state for the studio screen. */
data class StudioUiState(
    val tracks: List<TrackUiState> = emptyList(),
    val isPlaying: Boolean = false,
    val isRecording: Boolean = false,
    val playheadFrames: Long = 0L,
    val sampleRate: Int = 48000,
    val bpm: Double = 120.0,
    val beatsPerBar: Int = 4,
    val metronomeOn: Boolean = false,
    val loopEnabled: Boolean = false,
    val loopBars: Int = 4,
    val loopLengthFrames: Long = 0L,
    val btScoConnecting: Boolean = false,
    val latencyFrames: Int = 0,
    val calibration: CalibrationState = CalibrationState.IDLE,
    val inputs: List<com.looping.app.audio.AudioEndpoint> = emptyList(),
    val outputs: List<com.looping.app.audio.AudioEndpoint> = emptyList(),
    val selectedInputId: Int = 0,
    val selectedOutputId: Int = 0
) {
    val latencyMs: Double get() = if (sampleRate > 0) latencyFrames * 1000.0 / sampleRate else 0.0
}
