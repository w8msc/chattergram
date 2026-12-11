package org.chattergram.chattergram

import android.content.Context
import android.media.AudioDeviceCallback
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Handler
import android.os.Looper
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

/**
 * Lists the audio devices the app can use (built-in, wired and USB, e.g.
 * an AIOC or DigiRig) for Settings → Audio, and tells the app when one is
 * plugged in or removed. The C++ engine opens a device by its id
 * ("aaudio:<id>"); ids change when a device is plugged in again, so the app
 * saves the device's key and looks the id up each time.
 */
class MainActivity : FlutterActivity() {
    private var channel: MethodChannel? = null
    private var callback: AudioDeviceCallback? = null

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        val audio = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val ch = MethodChannel(flutterEngine.dartExecutor.binaryMessenger, "org.chattergram/audio")
        channel = ch
        ch.setMethodCallHandler { call, result ->
            when (call.method) {
                "devices" -> result.success(devices(audio))
                else -> result.notImplemented()
            }
        }
        val cb = object : AudioDeviceCallback() {
            override fun onAudioDevicesAdded(added: Array<out AudioDeviceInfo>) {
                channel?.invokeMethod("changed", null)
            }

            override fun onAudioDevicesRemoved(removed: Array<out AudioDeviceInfo>) {
                channel?.invokeMethod("changed", null)
            }
        }
        callback = cb
        audio.registerAudioDeviceCallback(cb, Handler(Looper.getMainLooper()))
    }

    override fun cleanUpFlutterEngine(flutterEngine: FlutterEngine) {
        callback?.let {
            (getSystemService(Context.AUDIO_SERVICE) as AudioManager).unregisterAudioDeviceCallback(it)
        }
        callback = null
        channel?.setMethodCallHandler(null)
        channel = null
        super.cleanUpFlutterEngine(flutterEngine)
    }

    private fun devices(audio: AudioManager): List<Map<String, Any>> {
        val out = mutableListOf<Map<String, Any>>()
        val seen = mutableSetOf<String>()
        for (d in audio.getDevices(AudioManager.GET_DEVICES_ALL)) {
            val kind = when (d.type) {
                AudioDeviceInfo.TYPE_BUILTIN_MIC, AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "builtin"
                AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_HEADSET -> "usb"
                AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "wired"
                else -> continue
            }
            val input = d.isSource
            val name = d.productName?.toString()?.trim().orEmpty()
            val label = when (kind) {
                "builtin" -> if (input) "Phone microphone" else "Phone speaker"
                "wired" -> if (input) "Headset microphone" else "Headphones"
                else -> if (name.isEmpty()) "USB audio" else name
            }
            val key = "$kind:" + (if (kind == "usb") name else "")
            // A device can appear more than once (e.g. USB device and headset).
            if (!seen.add("$input/$key")) continue
            out.add(mapOf("id" to d.id, "key" to key, "label" to label, "input" to input))
        }
        return out
    }
}
