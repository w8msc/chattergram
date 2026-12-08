// The operator's responsibility notice at start: accepting moves on (and is
// remembered per notice version), declining quits without saving.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/main.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shared_preferences/shared_preferences.dart';

class _NoEngine implements ModemEngine {
  @override
  Stream<EngineEvent> get events => const Stream.empty();

  @override
  OperatorNotice get operatorNotice => const OperatorNotice(
    version: 2,
    title: 'Amateur radio use only',
    intro: 'By using ChatterGram, you confirm that:',
    points: ['First point', 'Second point'],
    closing: 'Without a call sign, receive only.',
  );

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  late int micRequests;
  late int pops;

  Future<AppState> start(WidgetTester tester, Map<String, Object> prefs) async {
    SharedPreferences.setMockInitialValues(prefs);
    micRequests = 0;
    pops = 0;
    final messenger = tester.binding.defaultBinaryMessenger;
    // Microphone access never granted: the app stays on its own screens.
    messenger.setMockMethodCallHandler(
      const MethodChannel('flutter.baseflow.com/permissions/methods'),
      (call) async {
        if (call.method == 'requestPermissions') ++micRequests;
        return {7: 0};
      },
    );
    messenger.setMockMethodCallHandler(SystemChannels.platform, (call) async {
      if (call.method == 'SystemNavigator.pop') ++pops;
      return null;
    });
    final state = AppState(await Settings.load(), _NoEngine());
    await tester.pumpWidget(ChatterGramApp(state: state));
    await tester.pump();
    return state;
  }

  testWidgets('first start: shown before anything else; Accept moves on', (
    tester,
  ) async {
    final state = await start(tester, {});
    expect(find.text('Amateur radio use only'), findsOneWidget);
    expect(find.text('Second point'), findsOneWidget);
    expect(micRequests, 0, reason: 'nothing happens before accepting');
    await tester.tap(find.text('Accept'));
    await tester.pumpAndSettle();
    expect(find.text('Amateur radio use only'), findsNothing);
    expect(micRequests, 1);
    expect(state.settings.noticeAccepted, 2);
    expect((await Settings.load()).noticeAccepted, 2);
    // Saving settings later keeps it.
    await state.saveSettings();
    expect((await Settings.load()).noticeAccepted, 2);
  });

  testWidgets('Decline quits and saves nothing', (tester) async {
    await start(tester, {});
    await tester.tap(find.text('Decline'));
    await tester.pumpAndSettle();
    expect(pops, 1);
    expect(micRequests, 0);
    expect((await Settings.load()).noticeAccepted, 0);
  });

  testWidgets('accepted before: not shown', (tester) async {
    await start(tester, {'noticeAccepted': 2});
    expect(find.text('Amateur radio use only'), findsNothing);
    expect(micRequests, 1);
  });

  testWidgets('changed wording: asked again', (tester) async {
    await start(tester, {'noticeAccepted': 1});
    expect(find.text('Amateur radio use only'), findsOneWidget);
    expect(micRequests, 0);
  });
}
