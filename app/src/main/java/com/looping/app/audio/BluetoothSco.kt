package com.looping.app.audio

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import androidx.core.content.ContextCompat

/**
 * Routes microphone capture through a Bluetooth headset.
 *
 * Bluetooth A2DP is output-only; capturing from a BT mic requires the **SCO**
 * link (mono, ~8/16 kHz — Oboe resamples it up to the engine rate). Establishing
 * SCO is asynchronous, so callers get the resolved input device id via [onReady]
 * once the link is up, and hand that id to the native engine.
 *
 *  - Android 12+ (API 31): AudioManager.setCommunicationDevice(SCO) — synchronous.
 *  - Android 8–11: setMode(IN_COMMUNICATION) + startBluetoothSco(), then wait for
 *    ACTION_SCO_AUDIO_STATE_UPDATED == CONNECTED.
 */
class BluetoothSco(private val context: Context) {

    private val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
    private var receiver: BroadcastReceiver? = null
    private val handler = Handler(Looper.getMainLooper())
    private var timeout: Runnable? = null

    /** @param onReady receives the SCO input device id; @param onFail on timeout/error. */
    @Suppress("DEPRECATION") // legacy startBluetoothSco path for API 26–30
    fun start(onReady: (Int) -> Unit, onFail: () -> Unit) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            val sco = am.availableCommunicationDevices
                .firstOrNull { it.type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO }
            if (sco != null && am.setCommunicationDevice(sco)) onReady(sco.id) else onFail()
            return
        }

        // Legacy path (API 26–30): bring SCO up, then resolve the input device.
        am.mode = AudioManager.MODE_IN_COMMUNICATION
        receiver = object : BroadcastReceiver() {
            override fun onReceive(c: Context?, i: Intent?) {
                val state = i?.getIntExtra(
                    AudioManager.EXTRA_SCO_AUDIO_STATE,
                    AudioManager.SCO_AUDIO_STATE_ERROR
                )
                if (state == AudioManager.SCO_AUDIO_STATE_CONNECTED) {
                    cancelTimeout()
                    unregister()
                    val id = scoInputDeviceId()
                    if (id != null) onReady(id) else onFail()
                }
            }
        }
        ContextCompat.registerReceiver(
            context, receiver,
            IntentFilter(AudioManager.ACTION_SCO_AUDIO_STATE_UPDATED),
            ContextCompat.RECEIVER_NOT_EXPORTED
        )
        am.startBluetoothSco()
        am.isBluetoothScoOn = true
        timeout = Runnable { unregister(); onFail() }.also { handler.postDelayed(it, 4000) }
    }

    @Suppress("DEPRECATION")
    fun stop() {
        cancelTimeout()
        unregister()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            am.clearCommunicationDevice()
        } else {
            am.stopBluetoothSco()
            am.isBluetoothScoOn = false
            am.mode = AudioManager.MODE_NORMAL
        }
    }

    private fun scoInputDeviceId(): Int? =
        am.getDevices(AudioManager.GET_DEVICES_INPUTS)
            .firstOrNull { it.type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO }?.id

    private fun unregister() {
        receiver?.let { runCatching { context.unregisterReceiver(it) } }
        receiver = null
    }

    private fun cancelTimeout() {
        timeout?.let { handler.removeCallbacks(it) }
        timeout = null
    }
}
