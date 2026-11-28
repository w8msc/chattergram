// Tests for the parts that must behave like the desktop app.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/macros.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('macros', () {
    final now = DateTime.utc(2026, 11, 27, 9, 5);
    MacroContext ctx({String their = 'DL1ABC', String grid = 'FN31pr'}) =>
        MacroContext(myCall: 'N0CALL', myGrid: grid, theirCall: their, lastMessage: 'hello', now: now);

    test('text tags', () {
      final r = expandMacro('<CALL> de <MYCALL> <MYGRID4> <MYGRID> <UTC> <UDATE> <RXMSG>', ctx());
      expect(r.text, 'DL1ABC de N0CALL FN31 FN31pr 09:05Z 2026-11-27 hello');
      expect(r.missing, isEmpty);
      expect(r.transmit || r.ping || r.clear, isFalse);
    });

    test('action tags and lower case', () {
      final r = expandMacro('<clear>hi<TX><Ping>', ctx());
      expect(r.text, 'hi');
      expect(r.clear && r.transmit && r.ping, isTrue);
    });

    test('missing values and unknown tags', () {
      final r = expandMacro('<CALL> de <MYCALL> <FOO> <MYGRID4>', ctx(their: '', grid: ''));
      expect(r.text, ' de N0CALL <FOO> ');
      expect(r.missing, ['CALL', 'MYGRID4']);
    });

    test('defaults', () {
      final m = defaultMacros();
      expect(m.length, macroCount);
      expect(m[1].label, 'Answer');
      expect(expandMacro(m[1].text, ctx()).text, 'DL1ABC de N0CALL ');
      expect(m.skip(6).every((x) => x.isEmpty), isTrue);
    });
  });

  group('station', () {
    test('call signs', () {
      expect(validCallSign('N0CALL'), isTrue);
      expect(validCallSign('DL1ABC 2'), isTrue);
      expect(validCallSign(''), isFalse);
      expect(validCallSign('   '), isFalse);
      expect(validCallSign('N0/CALL'), isFalse);
      expect(validCallSign('TOOLONGCAL'), isFalse);
    });

    test('grid squares', () {
      expect(validStationGrid('FN31'), isTrue);
      expect(validStationGrid('FN31pr'), isTrue);
      expect(validStationGrid('fn31PR42'), isTrue);
      expect(validStationGrid('FN'), isFalse, reason: '2 characters are too vague to transmit with');
      expect(validStationGrid('FN3'), isFalse);
      expect(validStationGrid('ZZ99'), isFalse);
      expect(normalizeGrid('fn31PR'), 'FN31pr');
      expect(normalizeGrid('fn'), 'FN');
    });

    test('transmit lock', () {
      final s = Settings();
      expect(s.stationMissing, ['call sign', 'grid square']);
      s.callSign = 'N0CALL';
      expect(s.stationMissing, ['grid square']);
      s.grid = 'FN31pr';
      expect(s.stationComplete, isTrue);
    });
  });

  test('message log line matches the desktop format', () {
    final m = ChatMessage(MessageKind.received, 'DL1ABC', 'Received', 'line one\r\nline two');
    final line = messageLogLine(m);
    expect(line, matches(RegExp(r'^\d{4}-\d\d-\d\d \d\d:\d\d:\d\dZ  DL1ABC  Received: line one\n    line two\n$')));
    expect(messageLogLine(ChatMessage(MessageKind.info, '', 'Queue dropped')), endsWith('Z  -  Queue dropped\n'));
  });
}
