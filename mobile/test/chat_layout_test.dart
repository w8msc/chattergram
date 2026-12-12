// Main screen layout: the waterfall button in the top bar, and where Clear
// and the status go with the phone on its side.

import 'dart:typed_data';

import 'package:chattergram/app_state.dart';
import 'package:chattergram/chat_screen.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:chattergram/waterfall.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';

class _NoEngine implements ModemEngine {
  @override
  Stream<EngineEvent> get events => const Stream.empty();

  @override
  Stream<Uint8List> get spectrogram => const Stream.empty();

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  testWidgets('waterfall button hides and shows it, and is remembered', (
    tester,
  ) async {
    SharedPreferences.setMockInitialValues({'callSign': 'N0CALL'});
    final state = AppState(await Settings.load(), _NoEngine());
    await tester.pumpWidget(MaterialApp(home: ChatScreen(state: state)));
    expect(find.byType(Waterfall), findsOneWidget);

    await tester.tap(find.byTooltip('Hide waterfall'));
    await tester.pumpAndSettle();
    expect(find.byType(Waterfall), findsNothing);
    expect((await Settings.load()).showWaterfall, isFalse);

    await tester.tap(find.byTooltip('Show waterfall'));
    await tester.pumpAndSettle();
    expect(find.byType(Waterfall), findsOneWidget);
    expect((await Settings.load()).showWaterfall, isTrue);
  });

  testWidgets('on its side: Clear in the macro row, status in the top bar', (
    tester,
  ) async {
    SharedPreferences.setMockInitialValues({'callSign': 'N0CALL'});
    final state = AppState(await Settings.load(), _NoEngine());
    state.messages.add(ChatMessage(MessageKind.received, 'K1ABC', 'Received'));
    state.status = 'Test status';
    addTearDown(tester.view.reset);
    tester.view.devicePixelRatio = 1;

    tester.view.physicalSize = const Size(412, 915);
    await tester.pumpWidget(MaterialApp(home: ChatScreen(state: state)));
    expect(find.text('Clear'), findsOneWidget);
    expect(find.text('Test status'), findsOneWidget);
    expect(find.byTooltip('Clear messages'), findsNothing);

    tester.view.physicalSize = const Size(915, 412);
    await tester.pumpAndSettle();
    expect(find.text('Clear'), findsNothing);
    expect(find.text('Test status'), findsNothing);
    expect(
      find.descendant(
        of: find.byType(AppBar),
        matching: find.textContaining('Test status'),
      ),
      findsOneWidget,
    );
    // Still asks first.
    await tester.tap(find.byTooltip('Clear messages'));
    await tester.pumpAndSettle();
    expect(find.text('Clear messages?'), findsOneWidget);
    expect(state.messages, isNotEmpty);
    await tester.tap(find.text('Clear'));
    await tester.pumpAndSettle();
    expect(state.messages, isEmpty);
  });
}
