// The QSO in progress: choosing a caller starts it, in UTC, like the desktop.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';

class _NoEngine implements ModemEngine {
  @override
  Stream<EngineEvent> get events => const Stream.empty();

  @override
  dynamic noSuchMethod(Invocation invocation) => null;
}

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('choosing a caller starts the QSO now, in UTC', () async {
    final state = AppState(Settings(), _NoEngine());
    final before = DateTime.now().toUtc().subtract(const Duration(seconds: 1));
    state.selectCaller('n8sl');
    expect(state.otherCall, 'N8SL');
    final start = state.qsoStart!;
    expect(start.isUtc, isTrue);
    expect(start.isAfter(before), isTrue);

    // The same caller again keeps the start; a new one restarts it.
    state.qsoStart = DateTime.utc(2026, 1, 1, 12);
    state.selectCaller('N8SL');
    expect(state.qsoStart, DateTime.utc(2026, 1, 1, 12));
    state.selectCaller('K1ABC');
    expect(state.otherCall, 'K1ABC');
    expect(state.qsoStart!.isAfter(before), isTrue);
    expect(state.qsoEnd, isNull);
  });
}
