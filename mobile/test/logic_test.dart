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

    test('radio services', () {
      final s = Settings()..service = RadioService.gmrs;
      expect(s.stationMissing, ['call sign']);
      s.callSign = 'WRXX123';
      expect(s.stationComplete, isTrue);
      expect(s.txCallSign, 'WRXX123');
      s
        ..service = RadioService.frs
        ..callSign = '';
      expect(s.stationComplete, isTrue);
      expect(s.txCallSign, anonymousCall);
      s.callSign = 'BOB';
      expect(s.txCallSign, 'BOB');
      s.service = RadioService.ham;
      // Ham has its own call sign, not FRS's.
      expect(s.stationMissing, ['call sign', 'grid square']);
    });

    test('each service keeps its own call sign', () {
      final s = Settings()..callSign = 'N0CALL';
      s
        ..service = RadioService.gmrs
        ..callSign = 'WRXX123';
      expect(s.callSigns[RadioService.ham], 'N0CALL');
      expect(s.callSigns[RadioService.gmrs], 'WRXX123');
      s.service = RadioService.frs;
      expect(s.txCallSign, anonymousCall);
      s.service = RadioService.ham;
      expect(s.txCallSign, 'N0CALL');
    });

    test('macros and grid per service', () {
      final s = Settings()..grid = 'FN31pr';
      expect(s.macros.first.label, 'CQ');
      expect(s.stationGrid, 'FN31pr');
      s.macros = [const Macro('Mine', 'ham only'), ...s.macros.skip(1)];
      s.service = RadioService.gmrs;
      expect(s.macros.first.label, 'Calling');
      expect(s.stationGrid, '', reason: 'GMRS has no grid square');
      expect(s.stationMissing, ['call sign']);
      s.service = RadioService.ham;
      expect(s.macros.first.text, 'ham only');
      expect(defaultMacros(ham: false).length, macroCount);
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
