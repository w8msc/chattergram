// The Log QSO form: any amateur frequency, with its band, and a comment.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/qso_sheet.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

class _Engine implements ModemEngine {
  final records = <AdifRecord>[];

  @override
  Stream<EngineEvent> get events => const Stream.empty();

  @override
  String adifBand(double mhz) => mhz >= 14 && mhz <= 14.35
      ? '20m'
      : mhz >= 144 && mhz <= 148
      ? '2m'
      : '';

  @override
  String? adifAppend(String path, AdifRecord record, String version) {
    records.add(record);
    return null;
  }

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  test('formatMhz', () {
    expect(formatMhz(145.53), '145.530');
    expect(formatMhz(14.0705), '14.0705');
    expect(formatMhz(2304), '2304.000');
  });

  testWidgets('typed frequency is logged with its band and kept', (
    tester,
  ) async {
    SharedPreferences.setMockInitialValues({
      'callSign': 'N0CALL',
      'band': '2m',
      'radioFrequency': 145.53,
    });
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      const MethodChannel('plugins.flutter.io/path_provider'),
      (_) async => '/nonexistent',
    );
    final engine = _Engine();
    final state = AppState(await Settings.load(), engine)..otherCall = 'K1ABC';
    addTearDown(state.dispose);
    await tester.pumpWidget(
      MaterialApp(
        home: Scaffold(body: QsoSheet(state: state)),
      ),
    );
    final field = find.widgetWithText(TextField, 'Frequency (MHz)');
    expect(tester.widget<TextField>(field).controller!.text, '145.530');

    await tester.enterText(field, '99.5');
    await tester.tap(find.widgetWithText(FilledButton, 'Log QSO'));
    await tester.pump();
    expect(engine.records, isEmpty);
    expect(find.textContaining('not in an amateur band;'), findsOneWidget);
    expect(state.settings.freqMhz, 145.53);

    await tester.enterText(
      find.widgetWithText(TextField, 'Comment'),
      ' ChatterGram via 20m USB ',
    );
    await tester.enterText(field, '14,0705');
    await tester.pump();
    expect(find.text('Band: 20m (from the frequency)'), findsOneWidget);
    await tester.runAsync(() async {
      await tester.tap(find.widgetWithText(FilledButton, 'Log QSO'));
      await Future<void>.delayed(const Duration(milliseconds: 100));
    });
    expect(engine.records.single.freqMhz, 14.0705);
    expect(engine.records.single.band, '20m');
    expect(engine.records.single.comment, 'ChatterGram via 20m USB');
    expect(state.comment, isEmpty);
    final saved = await Settings.load();
    expect((saved.band, saved.freqMhz), ('20m', 14.0705));
  });
}
