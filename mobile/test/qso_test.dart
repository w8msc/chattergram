// The QSO in progress: choosing a caller starts it, in UTC, like the desktop.

import 'dart:async';

import 'package:chattergram/app_state.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

class _NoEngine implements ModemEngine {
  final received = StreamController<EngineEvent>.broadcast(sync: true);

  @override
  Stream<EngineEvent> get events => received.stream;

  // Enough of core/modem's same_station() for these tests: the base call
  // is the part with a digit.
  @override
  bool sameStation(String a, String b) {
    String base(String c) => c
        .toUpperCase()
        .split('/')
        .firstWhere((p) => p.contains(RegExp('[0-9]')), orElse: () => '');
    return base(a).isNotEmpty && base(a) == base(b);
  }

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('choosing a caller starts the QSO now, in UTC', () async {
    final state = AppState(Settings(), _NoEngine());
    final before = DateTime.now().toUtc().subtract(const Duration(seconds: 1));
    state.selectCaller('w1test');
    expect(state.otherCall, 'W1TEST');
    final start = state.qsoStart!;
    expect(start.isUtc, isTrue);
    expect(start.isAfter(before), isTrue);

    // The same caller again keeps the start; a new one restarts it.
    state.qsoStart = DateTime.utc(2026, 1, 1, 12);
    state.selectCaller('W1TEST');
    expect(state.qsoStart, DateTime.utc(2026, 1, 1, 12));
    state.selectCaller('K1ABC');
    expect(state.otherCall, 'K1ABC');
    expect(state.qsoStart!.isAfter(before), isTrue);
    expect(state.qsoEnd, isNull);

    // The header's W1AW keeps a W1AW/4 typed for the same station.
    state.setOtherCall('W1AW/4');
    state.qsoStart = DateTime.utc(2026, 1, 1, 12);
    state.selectCaller('W1AW');
    expect(state.otherCall, 'W1AW/4');
    expect(state.qsoStart, DateTime.utc(2026, 1, 1, 12));
  });

  test('a received ping says who sent it', () {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(
          const MethodChannel('plugins.flutter.io/path_provider'),
          (_) async => '/nonexistent',
        );
    final engine = _NoEngine();
    final state = AppState(Settings(), engine);
    engine.received.add(EngineEvent(EngineEventType.ping, callSign: 'K1ABC'));
    expect(state.messages.last.call, 'K1ABC');
    expect(state.messages.last.info, 'Received a ping from K1ABC');
  });

  test('a failed reception says why', () {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(
          const MethodChannel('plugins.flutter.io/path_provider'),
          (_) async => '/nonexistent',
        );
    final engine = _NoEngine();
    final state = AppState(Settings()..debugMode = true, engine);
    engine.received.add(
      EngineEvent(
        EngineEventType.decodeFailed,
        callSign: 'K1ABC',
        summary: 'SNR 1.4 dB (needs about 5)',
        hints: ['Too weak: the signal barely rose above the noise.'],
      ),
    );
    expect(state.messages.last.call, 'K1ABC');
    expect(
      state.messages.last.info,
      'Decoding failed\nSNR 1.4 dB (needs about 5)\n'
      'Too weak: the signal barely rose above the noise.',
    );
    expect(
      messageLogLine(state.messages.last),
      endsWith(
        'K1ABC  Decoding failed\n    SNR 1.4 dB (needs about 5)\n'
        '    Too weak: the signal barely rose above the noise.\n',
      ),
    );
  });

  test('without debugging mode a failed reception is one line', () {
    TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger
        .setMockMethodCallHandler(
          const MethodChannel('plugins.flutter.io/path_provider'),
          (_) async => '/nonexistent',
        );
    final engine = _NoEngine();
    final state = AppState(Settings(), engine);
    engine.received.add(
      EngineEvent(
        EngineEventType.decodeFailed,
        callSign: 'K1ABC',
        summary: 'SNR 1.4 dB (needs about 5)',
        hints: ['Too weak: the signal barely rose above the noise.'],
      ),
    );
    expect(state.messages.last.info, 'Decoding failed');
  });
}
