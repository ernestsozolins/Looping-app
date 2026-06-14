package com.looping.app.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.collectAsState
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import android.widget.Toast
import com.looping.app.ui.components.DeviceSelector
import com.looping.app.ui.components.LatencyPanel
import com.looping.app.ui.components.LoopPanel
import com.looping.app.ui.components.MetronomePanel
import com.looping.app.ui.components.TrackRow
import com.looping.app.ui.components.TransportBar
import com.looping.app.ui.theme.Accent
import com.looping.app.viewmodel.StudioViewModel

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun StudioScreen(vm: StudioViewModel) {
    val state by vm.state.collectAsState()
    val context = LocalContext.current
    var showSettings by remember { mutableStateOf(false) }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Looping", fontWeight = FontWeight.Bold) },
                actions = {
                    TextButton(onClick = {
                        vm.exportAll { file ->
                            Toast.makeText(context, "Exported to ${file.parent}", Toast.LENGTH_LONG).show()
                        }
                    }) { Text("Export") }
                    IconButton(onClick = { showSettings = !showSettings }) {
                        Icon(Icons.Filled.Tune, contentDescription = "Settings")
                    }
                }
            )
        }
    ) { padding ->
        Column(
            modifier = Modifier.fillMaxSize().padding(padding).padding(horizontal = 12.dp)
        ) {
            TransportBar(
                isPlaying = state.isPlaying,
                isRecording = state.isRecording,
                onRecord = { if (state.isRecording) vm.stopRecording() else vm.record() },
                onPlay = vm::play,
                onStop = vm::stop,
                onAddTrack = vm::addEmptyTrack
            )

            // Playhead readout
            val seconds = if (state.sampleRate > 0) state.playheadFrames.toDouble() / state.sampleRate else 0.0
            Text(
                "⏱ %02d:%05.2f   •   %d Hz   •   %d tracks".format(
                    (seconds / 60).toInt(), seconds % 60, state.sampleRate, state.tracks.size
                ),
                style = MaterialTheme.typography.bodySmall
            )

            if (showSettings) {
                HorizontalDivider(modifier = Modifier.padding(vertical = 8.dp))
                MetronomePanel(
                    bpm = state.bpm,
                    metronomeOn = state.metronomeOn,
                    onToggle = vm::toggleMetronome,
                    onBpm = vm::setBpm
                )
                LoopPanel(
                    loopEnabled = state.loopEnabled,
                    loopBars = state.loopBars,
                    loopSeconds = if (state.sampleRate > 0)
                        state.loopLengthFrames.toDouble() / state.sampleRate else 0.0,
                    onToggle = vm::toggleLoop,
                    onBars = vm::setLoopBars
                )
                LatencyPanel(
                    latencyMs = state.latencyMs,
                    calibration = state.calibration,
                    onCalibrate = vm::calibrateLatency,
                    onManual = vm::setManualLatencyMs
                )
                DeviceSelector("Input (mic / USB / BT)", state.inputs, state.selectedInputId, vm::selectInput)
                if (state.btScoConnecting) {
                    Text(
                        "Connecting Bluetooth SCO mic…",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.secondary
                    )
                }
                DeviceSelector("Output (speaker / BT)", state.outputs, state.selectedOutputId, vm::selectOutput)
                HorizontalDivider(modifier = Modifier.padding(vertical = 8.dp))
            }

            LazyColumn(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                items(state.tracks, key = { it.id }) { track ->
                    val progress = trackProgress(track.startFrame, track.lengthFrames, state.playheadFrames)
                    TrackRow(
                        track = track,
                        progress = progress,
                        accent = Accent,
                        onVolume = { vm.setVolume(track.id, it) },
                        onPan = { vm.setPan(track.id, it) },
                        onMute = { vm.toggleMute(track.id) },
                        onSolo = { vm.toggleSolo(track.id) },
                        onDelete = { vm.removeTrack(track.id) }
                    )
                }
            }

            if (state.tracks.isEmpty()) {
                Text(
                    "Tap ● to record your first track. Each new take overdubs while the others play back.",
                    style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 24.dp)
                )
            }
        }
    }
}

private fun trackProgress(startFrame: Long, lengthFrames: Long, playhead: Long): Float {
    if (lengthFrames <= 0) return -1f
    val local = playhead - startFrame
    if (local < 0 || local > lengthFrames) return -1f
    return (local.toDouble() / lengthFrames).toFloat()
}
