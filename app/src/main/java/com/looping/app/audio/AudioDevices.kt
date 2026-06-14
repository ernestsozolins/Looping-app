package com.looping.app.audio

import android.content.Context
import android.media.AudioDeviceInfo
import android.media.AudioManager

/** A selectable audio endpoint surfaced to the UI. */
data class AudioEndpoint(
    val id: Int,                 // AudioDeviceInfo.id, or 0 for "system default"
    val name: String,
    val type: Int,
    val isInput: Boolean
) {
    val isUsb: Boolean
        get() = type == AudioDeviceInfo.TYPE_USB_DEVICE ||
                type == AudioDeviceInfo.TYPE_USB_HEADSET ||
                type == AudioDeviceInfo.TYPE_USB_ACCESSORY
    val isBluetooth: Boolean
        get() = type == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP ||
                type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO
}

/**
 * Enumerates real input/output endpoints so the user can pick the Zoom H2n (USB)
 * for capture and Bluetooth / wired headphones for monitoring. The chosen ids
 * are handed to the native engine via setInput/OutputDeviceId().
 */
class AudioDevices(context: Context) {

    private val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager

    fun inputs(): List<AudioEndpoint> =
        listOf(defaultInput()) + am.getDevices(AudioManager.GET_DEVICES_INPUTS)
            .filter { it.isSource && it.type != AudioDeviceInfo.TYPE_TELEPHONY }
            .map { it.toEndpoint(isInput = true) }

    fun outputs(): List<AudioEndpoint> =
        listOf(defaultOutput()) + am.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
            .filter { it.isSink && it.type != AudioDeviceInfo.TYPE_TELEPHONY }
            .map { it.toEndpoint(isInput = false) }

    fun firstUsbInputId(): Int? =
        inputs().firstOrNull { it.isUsb }?.id

    private fun AudioDeviceInfo.toEndpoint(isInput: Boolean) =
        AudioEndpoint(id, "${productName} (${typeLabel(type)})", type, isInput)

    private fun defaultInput() = AudioEndpoint(0, "Default mic", -1, true)
    private fun defaultOutput() = AudioEndpoint(0, "Default output", -1, false)

    private fun typeLabel(type: Int): String = when (type) {
        AudioDeviceInfo.TYPE_BUILTIN_MIC -> "Built-in mic"
        AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "Speaker"
        AudioDeviceInfo.TYPE_USB_DEVICE,
        AudioDeviceInfo.TYPE_USB_HEADSET,
        AudioDeviceInfo.TYPE_USB_ACCESSORY -> "USB audio"
        AudioDeviceInfo.TYPE_WIRED_HEADSET,
        AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "Wired"
        AudioDeviceInfo.TYPE_BLUETOOTH_A2DP -> "Bluetooth"
        AudioDeviceInfo.TYPE_BLUETOOTH_SCO -> "Bluetooth SCO"
        else -> "Audio"
    }
}
