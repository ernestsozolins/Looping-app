package com.looping.app.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.FiberManualRecord
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

@Composable
fun TransportBar(
    isPlaying: Boolean,
    isRecording: Boolean,
    onRecord: () -> Unit,
    onPlay: () -> Unit,
    onStop: () -> Unit,
    onAddTrack: () -> Unit,
    modifier: Modifier = Modifier
) {
    Row(
        modifier = modifier.fillMaxWidth().padding(vertical = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(16.dp, androidx.compose.ui.Alignment.CenterHorizontally)
    ) {
        // Record / overdub — always creates a new track capturing mic-only input.
        FilledIconButton(
            onClick = onRecord,
            modifier = Modifier.size(64.dp).clip(CircleShape),
            colors = IconButtonDefaults.filledIconButtonColors(
                containerColor = if (isRecording) MaterialTheme.colorScheme.tertiary else Color(0xFF33333F)
            )
        ) {
            Icon(Icons.Filled.FiberManualRecord, contentDescription = "Record overdub",
                tint = MaterialTheme.colorScheme.tertiary)
        }

        FilledIconButton(
            onClick = onPlay,
            modifier = Modifier.size(64.dp).clip(CircleShape),
            colors = IconButtonDefaults.filledIconButtonColors(
                containerColor = if (isPlaying) MaterialTheme.colorScheme.primary else Color(0xFF33333F)
            )
        ) {
            Icon(Icons.Filled.PlayArrow, contentDescription = "Play")
        }

        FilledIconButton(
            onClick = onStop,
            modifier = Modifier.size(64.dp).clip(CircleShape),
            colors = IconButtonDefaults.filledIconButtonColors(containerColor = Color(0xFF33333F))
        ) {
            Icon(Icons.Filled.Stop, contentDescription = "Stop")
        }

        IconButton(onClick = onAddTrack, modifier = Modifier.size(64.dp)) {
            Icon(Icons.Filled.Add, contentDescription = "Add empty track")
        }
    }
}
