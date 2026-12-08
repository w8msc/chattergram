// Settings → Appearance: saved, and applied to the whole app on Save.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/main.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:chattergram/settings_screen.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// No modem: these tests only need an event stream to listen to.
class _NoEngine implements ModemEngine {
  @override
  Stream<EngineEvent> get events => const Stream.empty();

  @override
  OperatorNotice get operatorNotice => const OperatorNotice(
    version: 1,
    title: 'Notice',
    intro: 'Intro',
    points: ['Point'],
    closing: 'Closing',
  );

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  test('saved and loaded; unknown or missing follows the system', () async {
    SharedPreferences.setMockInitialValues({});
    expect((await Settings.load()).appearance, Appearance.system);
    for (final a in Appearance.values) {
      await (Settings()..appearance = a).save();
      expect((await Settings.load()).appearance, a);
    }
    SharedPreferences.setMockInitialValues({'appearance': 'sepia'});
    expect((await Settings.load()).appearance, Appearance.system);
  });

  testWidgets('the app uses the saved mode, also when it changes', (
    tester,
  ) async {
    SharedPreferences.setMockInitialValues({});
    // Microphone access never answered: the app stays on its first screen.
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(
      const MethodChannel('flutter.baseflow.com/permissions/methods'),
      (call) async => {7: 0},
    );
    final state = AppState(
      Settings()..appearance = Appearance.light,
      _NoEngine(),
    );
    await tester.pumpWidget(ChatterGramApp(state: state));
    ThemeMode? mode() =>
        tester.widget<MaterialApp>(find.byType(MaterialApp)).themeMode;
    expect(mode(), ThemeMode.light);
    state.settings.appearance = Appearance.dark;
    await state.saveSettings();
    await tester.pump();
    expect(mode(), ThemeMode.dark);
    state.settings.appearance = Appearance.system;
    await state.saveSettings();
    await tester.pump();
    expect(mode(), ThemeMode.system);
  });

  testWidgets('chosen in Settings, applied only by Save', (tester) async {
    SharedPreferences.setMockInitialValues({});
    tester.view.physicalSize = const Size(1080, 4800); // all rows built
    addTearDown(tester.view.reset);
    final state = AppState(Settings(), _NoEngine());
    await tester.pumpWidget(MaterialApp(home: SettingsScreen(state: state)));
    await tester.tap(find.text('Same as system'));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Dark').last);
    await tester.pumpAndSettle();
    expect(state.appearance.value, Appearance.system);
    await tester.tap(find.text('Save'));
    await tester.pumpAndSettle();
    expect(state.appearance.value, Appearance.dark);
    expect((await Settings.load()).appearance, Appearance.dark);
  });
}
