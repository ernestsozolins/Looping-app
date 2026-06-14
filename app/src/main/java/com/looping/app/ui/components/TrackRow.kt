package com.looping.app.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.looping.app.model.TrackUiState

@Composable
fun TrackRow(
    track: TrackUiState,
    progress: Float,
    accent: Color,
    onVolume: (Float) -> Unit,
    onPan: (Float) -> Unit,
    onMute: () -> Unit,
    onSolo: () -> Unit,
    onDelete: () -> Unit,
    modifier: Modifier = Modifier
) {
    Card(
        modifier = modifier.fillMaxWidth().padding(vertical = 4.dp),
        shape = RoundedCornerShape(10.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant)
    ) {
        Column(modifier = Modifier.padding(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(track.name, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))

                ToggleChip("M", track.muted, MaterialTheme.colorScheme.tertiary, onMute)
                ToggleChip("S", track.soloed, MaterialTheme.colorScheme.secondary, onSolo)
                IconButton(onClick = onDelete) {
                    Icon(Icons.Filled.Delete, contentDescription = "Delete track")
                }
            }

            WaveformView(
                peaks = track.waveform,
                progress = progress,
                color = accent,
                modifier = Modifier.padding(vertical = 6.dp)
            )

            // Volume
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Vol", fontSize = 12.sp, modifier = Modifier.width(36.dp))
                Slider(
                    value = track.volume,
                    onValueChange = onVolume,
                    valueRange = 0f..1.5f,
                    modifier = Modifier.weight(1f)
                )
            }
            // Pan
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Pan", fontSize = 12.sp, modifier = Modifier.width(36.dp))
                Slider(
                    value = track.pan,
                    onValueChange = onPan,
                    valueRange = -1f..1f,
                    modifier = Modifier.weight(1f)
                )
            }
        }
    }
}

@Composable
private fun ToggleChip(label: String, active: Boolean, activeColor: Color, onClick: () -> Unit) {
    TextButton(onClick = onClick) {
        Text(
            label,
            color = if (active) activeColor else Color.Gray,
            fontWeight = if (active) FontWeight.Bold else FontWeight.Normal
        )
    }
}
