package com.looping.app.viewmodel

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.looping.app.audio.AudioDevices
import com.looping.app.audio.BluetoothSco
import com.looping.app.audio.NativeAudioEngine
import com.looping.app.audio.RecordingService
import com.looping.app.model.CalibrationState
import com.looping.app.model.StudioUiState
import com.looping.app.model.TrackUiState
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import java.io.File

/**
 * Bridges the Compose UI and the native engine. Owns the engine lifecycle,
 * mirrors native state into [StudioUiState], and runs the playhead/calibration
 * polling loops. The audio itself never touches this class — it only issues
 * non-blocking commands and reads cheap atomics.
 */
class StudioViewModel(app: Application) : AndroidViewModel(app) {

    private val engine = NativeAudioEngine()
    private val devices = AudioDevices(app)
    private val bluetoothSco = BluetoothSco(app)

    private val _state = MutableStateFlow(StudioUiState())
    val state: StateFlow<StudioUiState> = _state.asStateFlow()

    private var pollJob: Job? = null
    private val waveformBuf = FloatArray(MAX_PEAKS)

    /** Call once RECORD_AUDIO has been granted. */
    fun onPermissionGranted() {
        if (engine.isInitialized) return
        engine.init()

        // Prefer a connected USB interface (e.g. Zoom H2n) for capture.
        devices.firstUsbInputId()?.let { engine.setInputDeviceId(it) }

        if (!engine.start()) return
        _state.update {
            it.copy(
                sampleRate = engine.sampleRate(),
                latencyFrames = engine.latencyFrames(),
                inputs = devices.inputs(),
                outputs = devices.outputs()
            )
        }
        engine.setMetronome(_state.value.bpm, _state.value.beatsPerBar, _state.value.metronomeOn)
        startPolling()
    }

    private fun startPolling() {
        pollJob?.cancel()
        pollJob = viewModelScope.launch {
            while (true) {
                _state.update {
                    it.copy(
                        playheadFrames = engine.playheadFrames(),
                        isPlaying = engine.isPlaying(),
                        isRecording = engine.isRecording(),
                        loopLengthFrames = engine.loopLengthFrames()
                    )
                }
                if (_state.value.isRecording) refreshWaveforms()
                if (_state.value.calibration == CalibrationState.RUNNING) {
                    val frames = engine.pollCalibration()
                    if (frames >= 0) {
                        _state.update {
                            it.copy(latencyFrames = frames, calibration = CalibrationState.DONE)
                        }
                    }
                }
                delay(33) // ~30 fps UI refresh
            }
        }
    }

    // --- Transport ---
    fun play() = engine.play()
    fun pause() = engine.pause()
    fun stop() {
        engine.stopTransport()
        if (_state.value.isRecording) stopRecording()
    }

    // --- Recording / overdub ---
    fun record() {
        val id = engine.startRecording()
        if (id > 0) {
            // Keep the mic alive if the user backgrounds the app mid-take.
            RecordingService.onStopRequested = { stopRecording() }
            RecordingService.start(getApplication())
            _state.update {
                it.copy(tracks = it.tracks + TrackUiState(id, "Track ${it.tracks.size + 1}"))
            }
        }
    }

    fun stopRecording() {
        engine.stopRecording()
        RecordingService.stop(getApplication())
        // Pull the waveform once the take is finalized.
        viewModelScope.launch {
            delay(60)
            refreshWaveforms()
        }
    }

    fun addEmptyTrack() {
        val id = engine.createTrack()
        if (id > 0) {
            _state.update {
                it.copy(tracks = it.tracks + TrackUiState(id, "Track ${it.tracks.size + 1}"))
            }
        }
    }

    fun removeTrack(id: Int) {
        engine.removeTrack(id)
        _state.update { it.copy(tracks = it.tracks.filterNot { t -> t.id == id }) }
    }

    // --- Per-track controls ---
    fun setVolume(id: Int, v: Float) = mutate(id) { engine.setVolume(id, v); it.copy(volume = v) }
    fun setPan(id: Int, p: Float) = mutate(id) { engine.setPan(id, p); it.copy(pan = p) }
    fun toggleMute(id: Int) = mutate(id) { engine.setMuted(id, !it.muted); it.copy(muted = !it.muted) }
    fun toggleSolo(id: Int) = mutate(id) { engine.setSoloed(id, !it.soloed); it.copy(soloed = !it.soloed) }

    private inline fun mutate(id: Int, transform: (TrackUiState) -> TrackUiState) {
        _state.update { s ->
            s.copy(tracks = s.tracks.map { if (it.id == id) transform(it) else it })
        }
    }

    private fun refreshWaveforms() {
        _state.update { s ->
            s.copy(tracks = s.tracks.map { t ->
                val n = engine.waveform(t.id, waveformBuf)
                t.copy(
                    waveform = waveformBuf.copyOf(n),
                    lengthFrames = engine.trackLength(t.id),
                    startFrame = engine.trackStart(t.id)
                )
            })
        }
    }

    // --- Metronome ---
    fun setBpm(bpm: Double) {
        _state.update { it.copy(bpm = bpm) }
        engine.setMetronome(bpm, _state.value.beatsPerBar, _state.value.metronomeOn)
    }

    fun toggleMetronome() {
        val on = !_state.value.metronomeOn
        _state.update { it.copy(metronomeOn = on) }
        engine.setMetronome(_state.value.bpm, _state.value.beatsPerBar, on)
    }

    // --- Looping (sound-on-sound) ---
    fun toggleLoop() {
        val on = !_state.value.loopEnabled
        // If a length is already known (from bars or a first take), keep it;
        // otherwise derive it from the current bars setting.
        if (on && _state.value.loopLengthFrames == 0L) applyLoopBars(_state.value.loopBars)
        engine.setLoopEnabled(on)
        _state.update { it.copy(loopEnabled = on, loopLengthFrames = engine.loopLengthFrames()) }
    }

    fun setLoopBars(bars: Int) {
        _state.update { it.copy(loopBars = bars) }
        applyLoopBars(bars)
    }

    private fun applyLoopBars(bars: Int) {
        val s = _state.value
        val framesPerBeat = s.sampleRate * 60.0 / s.bpm
        val frames = (framesPerBeat * s.beatsPerBar * bars).toLong()
        engine.setLoopLengthFrames(frames)
        _state.update { it.copy(loopLengthFrames = frames) }
    }

    // --- Latency compensation ---
    fun setManualLatencyMs(ms: Double) {
        val frames = (ms / 1000.0 * _state.value.sampleRate).toInt()
        engine.setManualLatencyFrames(frames)
        _state.update { it.copy(latencyFrames = frames, calibration = CalibrationState.IDLE) }
    }

    fun calibrateLatency() {
        _state.update { it.copy(calibration = CalibrationState.RUNNING) }
        engine.startCalibration()
        // Time-box the loopback: if no confident peak in ~1s, mark failed.
        viewModelScope.launch {
            delay(1200)
            if (_state.value.calibration == CalibrationState.RUNNING) {
                _state.update { it.copy(calibration = CalibrationState.FAILED) }
            }
        }
    }

    // --- Device routing ---
    fun selectInput(id: Int) {
        val ep = _state.value.inputs.firstOrNull { it.id == id }
        if (ep?.isBluetooth == true) {
            // A BT mic needs the SCO link up before Oboe can open that device.
            _state.update { it.copy(btScoConnecting = true) }
            bluetoothSco.start(
                onReady = { scoId ->
                    engine.setInputDeviceId(scoId)
                    _state.update { it.copy(selectedInputId = id, btScoConnecting = false) }
                    restartEngine()
                },
                onFail = { _state.update { it.copy(btScoConnecting = false) } }
            )
        } else {
            bluetoothSco.stop()   // tear down SCO if it was previously active
            engine.setInputDeviceId(id)
            _state.update { it.copy(selectedInputId = id) }
            restartEngine()
        }
    }

    fun selectOutput(id: Int) {
        engine.setOutputDeviceId(id)
        _state.update { it.copy(selectedOutputId = id) }
        restartEngine()
    }

    private fun restartEngine() {
        engine.stop()
        if (engine.start()) {
            _state.update {
                it.copy(sampleRate = engine.sampleRate(), latencyFrames = engine.latencyFrames())
            }
        }
    }

    // --- Export ---
    fun exportAll(onDone: (File) -> Unit) {
        viewModelScope.launch {
            val dir = File(getApplication<Application>().getExternalFilesDir(null), "exports").apply { mkdirs() }
            for (t in _state.value.tracks) {
                engine.exportStem(t.id, File(dir, "${t.name.replace(' ', '_')}.wav").absolutePath)
            }
            val master = File(dir, "master.wav")
            engine.exportMaster(master.absolutePath)
            onDone(master)
        }
    }

    override fun onCleared() {
        pollJob?.cancel()
        RecordingService.onStopRequested = null
        RecordingService.stop(getApplication())
        bluetoothSco.stop()
        engine.release()
        super.onCleared()
    }

    companion object {
        const val MAX_PEAKS = 600
    }
}
