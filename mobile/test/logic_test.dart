// Tests for the parts that must behave like the desktop app.

import 'package:chattergram/app_state.dart';
import 'package:chattergram/macros.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('macros', () {
    final now = DateTime.utc(2026, 11, 27, 9, 5);
    MacroContext ctx({String their = 'DL1ABC', String grid = 'FN31pr'}) =>
        MacroContext(
          myCall: 'N0CALL',
          myGrid: grid,
          theirCall: their,
          lastMessage: 'hello',
          now: now,
        );

    test('text tags', () {
      final r = expandMacro(
        '<CALL> de <MYCALL> <MYGRID4> <MYGRID> <UTC> <UDATE> <RXMSG>',
        ctx(),
      );
      expect(r.text, 'DL1ABC de N0CALL FN31 FN31pr 09:05Z 2026-11-27 hello');
      expect(r.missing, isEmpty);
      expect(r.transmit || r.ping || r.clear, isFalse);
    });

    test('action tags and lower case', () {
      final r = expandMacro('<clear>hi<TX><Ping>', ctx());
      expect(r.text, 'hi');
      expect(r.clear && r.transmit && r.ping, isTrue);
    });

    test('RESET_QSO, and every time is UTC', () {
      var r = expandMacro('73 <CALL><reset_qso><RESET_QSOX>', ctx());
      expect(r.resetQso && !r.clear, isTrue);
      expect(r.text, '73 DL1ABC<RESET_QSOX>');
      // A local clock (here UTC+5 as an offset date) still gives UTC.
      r = expandMacro(
        '<TIME> <DATE> <UTC> <UDATE>',
        MacroContext(
          myCall: 'N0CALL',
          myGrid: '',
          theirCall: '',
          lastMessage: '',
          now: DateTime.utc(2026, 11, 27, 21, 5).toLocal(),
        ),
      );
      expect(r.text, '21:05 2026-11-27 21:05Z 2026-11-27');
    });

    test('missing values and unknown tags', () {
      final r = expandMacro(
        '<CALL> de <MYCALL> <FOO> <MYGRID4>',
        ctx(their: '', grid: ''),
      );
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
      expect(
        validStationGrid('FN'),
        isFalse,
        reason: '2 characters are too vague to transmit with',
      );
      expect(validStationGrid('FN3'), isFalse);
      expect(validStationGrid('ZZ99'), isFalse);
      expect(normalizeGrid('fn31PR'), 'FN31pr');
      expect(normalizeGrid('fn'), 'FN');
    });

    test('call sign fields are upper case', () {
      var v = const TextEditingValue(text: 'dl1abc/p 12345');
      for (final f in callSignFormatters()) {
        v = f.formatEditUpdate(const TextEditingValue(), v);
      }
      expect(v.text, 'DL1ABCP 1');
    });

    test('transmit lock', () {
      final s = Settings();
      expect(s.stationMissing, ['call sign']);
      s.callSign = 'N0CALL';
      expect(s.stationComplete, isTrue, reason: 'grid square is optional');
      s.grid = 'FN';
      expect(s.stationMissing, ['grid square'], reason: 'set but unusable');
      s.grid = 'FN31pr';
      expect(s.stationComplete, isTrue);
    });
  });

  group('QSO fields', () {
    test('date and time tidying', () {
      expect(normalizeQsoDate('20261128'), '2026-11-28');
      expect(normalizeQsoDate(' 2026-1128 '), '2026-11-28');
      expect(normalizeQsoDate('2026-11'), '2026-11');
      expect(normalizeQsoTime('1430'), '14:30:00');
      expect(normalizeQsoTime('143005'), '14:30:05');
      expect(normalizeQsoTime('14:30'), '14:30:00');
      expect(normalizeQsoTime('143'), '143');
    });

    test('parse', () {
      expect(
        parseQsoTime('2026-11-28', '14:30:05'),
        DateTime.utc(2026, 11, 28, 14, 30, 5),
      );
      expect(parseQsoTime('2026-11-28', '25:00:00'), isNull);
      expect(parseQsoTime('2026-02-30', '12:00:00'), isNull);
      expect(parseQsoTime('2026-11', '12:00:00'), isNull);
    });

    test('CQ clears the other station (same rule as the desktop)', () {
      for (final t in [
        'CQ CQ CQ de W8MSC W8MSC pse k',
        'cq dx',
        '  CQ',
        'CQ,CQ de N0CALL',
      ]) {
        expect(isCqCall(t), isTrue, reason: t);
      }
      for (final t in [
        'W8MSC de N8SL CQ?',
        'CQD',
        'QCQ',
        '',
        'N8SL de W8MSC: thanks, 73!',
      ]) {
        expect(isCqCall(t), isFalse, reason: t);
      }
    });

    test('their grid square', () {
      expect(validTheirGrid('JO62qm'), isTrue);
      expect(validTheirGrid('JO62'), isTrue);
      expect(validTheirGrid('JO'), isTrue);
      expect(validTheirGrid('JO62qm42'), isFalse, reason: 'up to 6 characters');
      expect(validTheirGrid('JO6'), isFalse);
    });
  });

  test('message log line matches the desktop format', () {
    final m = ChatMessage(
      MessageKind.received,
      'DL1ABC',
      'Received',
      'line one\r\nline two',
    );
    final line = messageLogLine(m);
    expect(
      line,
      matches(
        RegExp(
          r'^\d{4}-\d\d-\d\d \d\d:\d\d:\d\dZ  DL1ABC  Received: line one\n    line two\n$',
        ),
      ),
    );
    expect(
      messageLogLine(ChatMessage(MessageKind.info, '', 'Queue dropped')),
      endsWith('Z  -  Queue dropped\n'),
    );
  });
}
