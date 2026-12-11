// The phone's navigation bar never covers the app: lists end and bottom
// sheets sit above it, also with the keyboard open.

import 'package:chattergram/main.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

const _bar = 48.0; // navigation bar height, logical pixels

void main() {
  late Size screen;

  Future<void> pump(WidgetTester tester, Widget home) async {
    tester.view.physicalSize = const Size(1080, 2400);
    tester.view.devicePixelRatio = 3;
    tester.view.padding = const FakeViewPadding(top: 24 * 3, bottom: _bar * 3);
    tester.view.viewPadding = const FakeViewPadding(
      top: 24 * 3,
      bottom: _bar * 3,
    );
    addTearDown(tester.view.reset);
    screen = tester.view.physicalSize / tester.view.devicePixelRatio;
    await tester.pumpWidget(
      MaterialApp(
        builder: (context, child) => ClearOfSystemBars(child: child!),
        home: home,
      ),
    );
  }

  testWidgets('the end of a list stays above the navigation bar', (
    tester,
  ) async {
    await pump(
      tester,
      Scaffold(
        appBar: AppBar(title: const Text('List')),
        body: ListView(
          children: [
            for (var i = 0; i < 30; i++)
              ListTile(key: ValueKey(i), title: Text('$i')),
          ],
        ),
      ),
    );
    await tester.drag(find.byType(ListView), const Offset(0, -5000));
    await tester.pumpAndSettle();
    final last = tester.getRect(find.byKey(const ValueKey(29)));
    expect(last.bottom, lessThanOrEqualTo(screen.height - _bar));
  });

  testWidgets('a bottom sheet\'s buttons stay above the navigation bar', (
    tester,
  ) async {
    await pump(
      tester,
      Builder(
        builder: (context) => Scaffold(
          body: Center(
            child: TextButton(
              onPressed: () => showModalBottomSheet<void>(
                context: context,
                builder: (_) => const Align(
                  alignment: Alignment.bottomCenter,
                  heightFactor: 1,
                  child: Text('Save'),
                ),
              ),
              child: const Text('open'),
            ),
          ),
        ),
      ),
    );
    await tester.tap(find.text('open'));
    await tester.pumpAndSettle();
    final save = tester.getRect(find.text('Save'));
    expect(save.bottom, lessThanOrEqualTo(screen.height - _bar));
  });

  testWidgets('with the keyboard open, insets are not counted twice', (
    tester,
  ) async {
    await pump(tester, const SizedBox());
    tester.view.viewInsets = const FakeViewPadding(bottom: 300 * 3);
    late EdgeInsets insets;
    await tester.pumpWidget(
      MaterialApp(
        builder: (context, child) => ClearOfSystemBars(child: child!),
        home: Builder(
          builder: (context) {
            insets = MediaQuery.viewInsetsOf(context);
            return const SizedBox();
          },
        ),
      ),
    );
    expect(insets.bottom, 300 - _bar);
  });
}
