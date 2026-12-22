// The phone's position for the <GPS> macro, like the desktop's
// app/gps_source.cc with the computer's location. Runs only while a macro
// uses <GPS> (AppState.updateGps), so nobody is asked for location access
// otherwise.

import 'dart:async';

import 'package:geolocator/geolocator.dart';

import 'native.dart';

/// Where positions come from; replaced by a fake in tests.
abstract class PhoneGps {
  /// Starts updates, asking for permission first if needed. Returns null
  /// when running, otherwise why not (for the status line).
  Future<String?> start(void Function(GpsPosition) onPosition);

  Future<void> stop();
}

class GeolocatorGps implements PhoneGps {
  StreamSubscription<Position>? _sub;

  @override
  Future<String?> start(void Function(GpsPosition) onPosition) async {
    await stop();
    if (!await Geolocator.isLocationServiceEnabled()) {
      return 'location is turned off on the phone';
    }
    var permission = await Geolocator.checkPermission();
    if (permission == LocationPermission.denied) {
      permission = await Geolocator.requestPermission();
    }
    if (permission == LocationPermission.denied ||
        permission == LocationPermission.deniedForever) {
      return 'location access was denied; allow it in the app settings';
    }
    final settings = AndroidSettings(
      accuracy: LocationAccuracy.high,
      intervalDuration: const Duration(seconds: 5),
      // GGA carries the altitude above mean sea level.
      useMSLAltitude: true,
    );
    _sub = Geolocator.getPositionStream(locationSettings: settings).listen(
      (p) => onPosition(
        GpsPosition(
          latitude: p.latitude,
          longitude: p.longitude,
          time: p.timestamp,
          altitude: p.hasAltitude ? p.altitude : null,
        ),
      ),
      onError: (_) {},
    );
    return null;
  }

  @override
  Future<void> stop() async {
    await _sub?.cancel();
    _sub = null;
  }
}
