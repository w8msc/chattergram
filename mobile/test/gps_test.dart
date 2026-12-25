// The <GPS> macro on the phone: the position is read only while a macro
// uses the tag, and a missing or stale fix is reported, like the desktop.

import 'dart:async';

import 'package:chattergram/app_state.dart';
import 'package:chattergram/macros.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/phone_gps.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shared_preferences/shared_preferences.dart';

class _FakeEngine implements ModemEngine {
  final received = StreamController<EngineEvent>.broadcast(sync: true);

  @override
  Stream<EngineEvent> get events => received.stream;

  // Enough of core/nmea's format_gga() to tell positions apart.
  @override
  String formatGga(GpsPosition p) => 'GGA ${p.latitude} ${p.longitude}';

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

class _FakeGps implements PhoneGps {
  _FakeGps({this.error});

  final String? error;
  void Function(GpsPosition)? onPosition;
  int starts = 0, stops = 0;

  @override
  Future<String?> start(void Function(GpsPosition) onPosition) async {
    starts++;
    if (error == null) this.onPosition = onPosition;
    return error;
  }

  @override
  Future<void> stop() async {
    stops++;
    onPosition = null;
  }
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('the tag', () {
    expect(usesGpsTag('pos <gps> k'), isTrue);
    expect(usesGpsTag('GPS'), isFalse);
    var r = expandMacro('QTH <GPS>', MacroContext(gps: r'$GPGGA,1*47'));
    expect(r.text, r'QTH $GPGGA,1*47');
    expect(r.missing, isEmpty);
    r = expandMacro('QTH <GPS>', MacroContext());
    expect(r.text, 'QTH ');
    expect(r.missing, ['GPS']);
    expect(macroTags.any((t) => t.$1 == '<GPS>'), isTrue);
  });

  test('runs only while a macro uses <GPS>', () async {
    SharedPreferences.setMockInitialValues({});
    final gps = _FakeGps();
    final state = AppState(Settings(), _FakeEngine(), phoneGps: gps);
    await state.updateGps();
    expect(gps.starts, 0, reason: 'default macros have no <GPS>');
    expect(state.gpsStatus, 'GPS is off');

    state.settings.macros[6] = const Macro('Pos', 'QTH <GPS> de <MYCALL>');
    state.settings.callSign = 'W1TEST';
    await state.updateGps();
    expect(gps.starts, 1);
    expect(state.runMacro(6, ''), 'QTH  de W1TEST');
    expect(state.status, contains('Nothing to insert for GPS'));
    expect(state.status, contains('waiting for a position'));

    gps.onPosition!(
      GpsPosition(latitude: 41.5, longitude: -81.25, time: DateTime.now()),
    );
    expect(state.runMacro(6, ''), 'QTH GGA 41.5 -81.25 de W1TEST');

    // A fix older than the limit does not count.
    gps.onPosition!(
      GpsPosition(
        latitude: 41.5,
        longitude: -81.25,
        time: DateTime.now().subtract(
          AppState.gpsMaxAge + const Duration(seconds: 1),
        ),
      ),
    );
    expect(state.currentGga, isEmpty);
    expect(state.gpsStatus, 'the position is out of date');

    state.settings.macros[6] = const Macro();
    await state.updateGps();
    expect(gps.stops, 1);
    expect(state.currentGga, isEmpty);
  });

  test('denied location is reported', () async {
    final gps = _FakeGps(error: 'location access was denied');
    final state = AppState(Settings(), _FakeEngine(), phoneGps: gps);
    state.settings.macros[0] = const Macro('Pos', '<GPS>');
    await state.updateGps();
    state.runMacro(0, '');
    expect(state.status, contains('location access was denied'));
  });
}
