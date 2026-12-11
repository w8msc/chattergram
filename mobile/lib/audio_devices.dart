// The phone's audio devices (built-in, wired, USB such as an AIOC or
// DigiRig), from Android's AudioManager through MainActivity.kt.

import 'dart:async';

import 'package:flutter/services.dart';

class AudioDeviceInfo {
  const AudioDeviceInfo({
    required this.id,
    required this.key,
    required this.label,
    required this.input,
  });

  /// Android's id for this connection; it changes when plugged in again.
  final int id;

  /// What Settings saves, e.g. "usb:All-In-One-Cable" or "builtin:".
  final String key;

  final String label;
  final bool input;
}

/// The label for a saved device [key] when it isn't connected.
String labelOfKey(String key) {
  final i = key.indexOf(':');
  final kind = i < 0 ? key : key.substring(0, i);
  final name = i < 0 ? '' : key.substring(i + 1);
  return switch (kind) {
    'builtin' => 'Phone',
    'wired' => 'Headset',
    _ => name.isEmpty ? 'USB audio' : name,
  };
}

/// The native engine's name for the saved device [key]: "" for the system's
/// choice, `aaudio:<id>` when connected, otherwise the device's label, which
/// the engine reports as not connected (it never falls back to another).
String engineDeviceName(
  String key,
  List<AudioDeviceInfo> devices, {
  required bool input,
}) {
  if (key.isEmpty) return '';
  for (final d in devices) {
    if (d.input == input && d.key == key) return 'aaudio:${d.id}';
  }
  return labelOfKey(key);
}

class AudioDevices {
  AudioDevices() {
    _channel.setMethodCallHandler((call) async {
      if (call.method == 'changed') _changes.add(null);
    });
  }

  static const _channel = MethodChannel('org.chattergram/audio');
  final _changes = StreamController<void>.broadcast();

  /// A device was plugged in or removed.
  Stream<void> get changes => _changes.stream;

  Future<List<AudioDeviceInfo>> list() async {
    try {
      final r = await _channel.invokeListMethod<Map<Object?, Object?>>(
        'devices',
      );
      return [
        for (final m in r ?? const <Map<Object?, Object?>>[])
          AudioDeviceInfo(
            id: m['id'] as int,
            key: m['key'] as String,
            label: m['label'] as String,
            input: m['input'] as bool,
          ),
      ];
    } on MissingPluginException {
      return const []; // tests, other platforms
    } on PlatformException {
      return const [];
    }
  }
}
