package com.looping.app.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AssistChip
import androidx.compose.material3.AssistChipDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.looping.app.model.CalibrationState

@Composable
fun MetronomePanel(
    bpm: Double,
    metronomeOn: Boolean,
    onToggle: () -> Unit,
    onBpm: (Double) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(modifier = modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            FilterChip(
                selected = metronomeOn,
                onClick = onToggle,
                label = { Text("Click") }
            )
            Text(
                "  ${bpm.toInt()} BPM",
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier.padding(start = 8.dp)
            )
        }
        Slider(
            value = bpm.toFloat(),
            onValueChange = { onBpm(it.toDouble()) },
            valueRange = 40f..240f
        )
    }
}

@Composable
fun LoopPanel(
    loopEnabled: Boolean,
    loopBars: Int,
    loopSeconds: Double,
    onToggle: () -> Unit,
    onBars: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(modifier = modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            FilterChip(selected = loopEnabled, onClick = onToggle, label = { Text("Loop (sound-on-sound)") })
            if (loopEnabled && loopSeconds > 0) {
                Text("  %.2fs cycle".format(loopSeconds), modifier = Modifier.padding(start = 8.dp))
            }
        }
        Row(
            modifier = Modifier.padding(top = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("Bars:", fontWeight = FontWeight.SemiBold)
            listOf(1, 2, 4, 8).forEach { bars ->
                FilterChip(
                    selected = loopBars == bars,
                    onClick = { onBars(bars) },
                    label = { Text("$bars") }
                )
            }
        }
    }
}

@Composable
fun LatencyPanel(
    latencyMs: Double,
    calibration: CalibrationState,
    onCalibrate: () -> Unit,
    onManual: (Double) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(modifier = modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Latency comp: ", fontWeight = FontWeight.SemiBold)
            Text("%.1f ms".format(latencyMs))
            val status = when (calibration) {
                CalibrationState.RUNNING -> "  • measuring…"
                CalibrationState.DONE -> "  • measured ✓"
                CalibrationState.FAILED -> "  • weak signal, retry"
                CalibrationState.IDLE -> ""
            }
            if (status.isNotEmpty()) {
                Text(
                    status,
                    color = if (calibration == CalibrationState.FAILED)
                        MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.secondary
                )
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            AssistChip(
                onClick = onCalibrate,
                label = { Text("Auto-calibrate (loopback)") },
                colors = AssistChipDefaults.assistChipColors()
            )
        }
        // Manual fine-tune slider (0..400 ms covers wired through Bluetooth).
        Slider(
            value = latencyMs.toFloat().coerceIn(0f, 400f),
            onValueChange = { onManual(it.toDouble()) },
            valueRange = 0f..400f
        )
    }
}
