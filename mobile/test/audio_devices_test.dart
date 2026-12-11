// Choosing audio devices: the saved key is looked up in the connected
// devices each time (Android ids change when a device is plugged in again),
// and a missing device is never replaced by another one.

import 'package:chattergram/audio_devices.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shared_preferences/shared_preferences.dart';

const _devices = [
  AudioDeviceInfo(id: 2, key: 'builtin:', label: 'Phone speaker', input: false),
  AudioDeviceInfo(
    id: 3,
    key: 'builtin:',
    label: 'Phone microphone',
    input: true,
  ),
  AudioDeviceInfo(
    id: 41,
    key: 'usb:All-In-One-Cable',
    label: 'All-In-One-Cable',
    input: true,
  ),
  AudioDeviceInfo(
    id: 42,
    key: 'usb:All-In-One-Cable',
    label: 'All-In-One-Cable',
    input: false,
  ),
];

void main() {
  test('automatic leaves the choice to the phone', () {
    expect(engineDeviceName('', _devices, input: true), '');
  });

  test('a connected device is opened by its current id, per direction', () {
    expect(
      engineDeviceName('usb:All-In-One-Cable', _devices, input: true),
      'aaudio:41',
    );
    expect(
      engineDeviceName('usb:All-In-One-Cable', _devices, input: false),
      'aaudio:42',
    );
    expect(engineDeviceName('builtin:', _devices, input: true), 'aaudio:3');
  });

  test('a missing device is named, so the engine reports it missing', () {
    expect(engineDeviceName('usb:DigiRig', _devices, input: true), 'DigiRig');
    expect(
      engineDeviceName('usb:All-In-One-Cable', [], input: false),
      'All-In-One-Cable',
    );
  });

  test('the chosen devices are saved', () async {
    SharedPreferences.setMockInitialValues({});
    final s = await Settings.load();
    expect((s.inputDevice, s.outputDevice), ('', ''));
    s
      ..inputDevice = 'usb:All-In-One-Cable'
      ..outputDevice = 'usb:All-In-One-Cable';
    await s.save();
    final t = await Settings.load();
    expect(t.inputDevice, 'usb:All-In-One-Cable');
    expect(t.outputDevice, 'usb:All-In-One-Cable');
  });
}
