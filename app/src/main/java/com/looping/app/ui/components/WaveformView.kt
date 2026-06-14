package com.looping.app.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

/**
 * Renders a precomputed peak envelope as a mirrored waveform, with an optional
 * playhead cursor. Peaks come straight from the native engine
 * (AudioEngine::getTrackWaveform), so no PCM is shipped across JNI for drawing.
 */
@Composable
fun WaveformView(
    peaks: FloatArray,
    progress: Float,          // 0..1 playhead position within the visible take
    color: Color,
    modifier: Modifier = Modifier
) {
    Canvas(modifier = modifier.fillMaxWidth().height(56.dp)) {
        if (peaks.isEmpty()) return@Canvas
        val midY = size.height / 2f
        val step = size.width / peaks.size
        for (i in peaks.indices) {
            val h = peaks[i] * midY
            val x = i * step
            drawLine(
                color = color,
                start = androidx.compose.ui.geometry.Offset(x, midY - h),
                end = androidx.compose.ui.geometry.Offset(x, midY + h),
                strokeWidth = step.coerceAtLeast(1f)
            )
        }
        if (progress in 0f..1f) {
            val px = size.width * progress
            drawLine(
                color = Color.White,
                start = androidx.compose.ui.geometry.Offset(px, 0f),
                end = androidx.compose.ui.geometry.Offset(px, size.height),
                strokeWidth = 2f
            )
        }
    }
}
