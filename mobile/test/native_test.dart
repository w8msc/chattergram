// Tests of the native library through dart:ffi, using the desktop build of
// libchattergram_ffi (cmake -S mobile/native -B build-ffi). Skipped when it
// hasn't been built.

import 'dart:ffi';
import 'dart:io';

import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  final ext = Platform.isMacOS ? 'dylib' : 'so';
  final path = '../build-ffi/libchattergram_ffi.$ext';
  final missing = !File(path).existsSync();

  test('split matches the desktop rules', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final parts = engine.split('word ' * 60);
    expect(parts.length, 2);
    expect(parts.first.length, lessThanOrEqualTo(payloadMax));
  }, skip: missing ? 'build $path first' : false);

  test('input level and recordings without a running engine', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    engine.stop();
    expect(engine.inputLevel(), isNull);
    engine.setRecording('', RecordingMode.off);
  }, skip: missing ? 'build $path first' : false);

  test('ham band plans', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final us = engine.bandPresets(iaru: false);
    final r1 = engine.bandPresets(iaru: true);
    expect(us.length, 70);
    expect(r1.length, 60);
    final us2m = us.where((p) => p.band == '2m').toList();
    expect(us2m.length, 10);
    expect(us2m.first.usb, isFalse);
    expect(us2m.last.usb, isTrue);
    expect(
      us.any((p) => p.band == '4m'),
      isFalse,
      reason: '4m is not a US band',
    );
    expect(r1.any((p) => p.band == '1.25m'), isFalse);
    expect(engine.adifBand(145.53), '2m');
    expect(engine.adifBand(446.05), '70cm');
    expect(engine.adifBand(462.5625), '', reason: 'GMRS is no ham band');
  }, skip: missing ? 'build $path first' : false);

  test('ADIF record', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final dir = Directory.systemTemp.createTempSync('chattergram_test');
    addTearDown(() => dir.deleteSync(recursive: true));
    final file = '${dir.path}/test.adif';
    final error = engine.adifAppend(
      file,
      AdifRecord(
        call: 'DL1ABC',
        stationCallsign: 'N0CALL',
        timeOn: DateTime.utc(2026, 11, 28, 14, 2, 30),
        timeOff: DateTime.utc(2026, 11, 28, 14, 7),
        band: '2m',
        freqMhz: 145.53,
        myGrid: 'FN31pr',
        grid: 'JO62qm',
        rstSent: '59',
        rstRcvd: '57',
      ),
      'test',
    );
    expect(error, isNull);
    final text = File(file).readAsStringSync();
    for (final field in [
      '<ADIF_VER:5>3.1.8',
      '<CALL:6>DL1ABC',
      '<QSO_DATE:8>20261128',
      '<TIME_ON:6>140230',
      '<TIME_OFF:6>140700',
      '<MODE:4>OFDM',
      '<BAND:2>2m',
      '<STATION_CALLSIGN:6>N0CALL',
      '<GRIDSQUARE:6>JO62qm',
      '<MY_GRIDSQUARE:6>FN31pr',
      '<RST_SENT:2>59',
      '<RST_RCVD:2>57',
      '<EOR>',
    ]) {
      expect(text, contains(field));
    }
    expect(
      engine.adifAppend(
        '',
        AdifRecord(call: '', stationCallsign: '', timeOn: DateTime.now()),
        'test',
      ),
      isNotNull,
    );
  }, skip: missing ? 'build $path first' : false);

  test('operator notice comes from the shared core', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final n = engine.operatorNotice;
    expect(n.version, greaterThanOrEqualTo(1));
    expect(n.title, 'Amateur radio use only');
    expect(n.points.length, 4);
    expect(n.points.first, startsWith('You will transmit only'));
    expect(n.closing, contains('receives only'));
    for (final word in ['FCC', 'ARRL', 'Part 97']) {
      expect('${n.intro} ${n.points.join(' ')}', isNot(contains(word)));
    }
  }, skip: missing ? 'build $path first' : false);

  test('screenshot demo comes from the shared core', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final d = engine.demoScene;
    expect(d.myCall, 'N0CALL');
    expect(d.otherCall, 'W1TEST');
    expect(d.band, '2m');
    expect(d.freqMhz, closeTo(145.53, 1e-9));
    expect(d.draft, isNotEmpty);
    expect(d.messages.length, 6);
    expect(d.messages.first.kind, 'S');
    expect(d.messages.first.text, startsWith('CQ CQ CQ de N0CALL'));
    expect(d.messages[1].kind, 'I');
    expect(d.messages[1].text, isEmpty);
    expect(d.messages.last.call, 'K9DEMO');
    expect(
      d.messages.first.ago,
      greaterThan(d.messages.last.ago),
      reason: 'oldest first',
    );
  }, skip: missing ? 'build $path first' : false);

  test('grid square from a received message (shared core)', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    expect(
      engine.gridInMessage('W8MSC de W1TEST: copied you fine, grid EN82.'),
      'EN82',
    );
    expect(engine.gridInMessage('GRID SQUARE fn31PR, 73'), 'FN31pr');
    expect(engine.gridInMessage('gridlock EN82'), '');
    expect(engine.namesCall('W8MSC/P de W1TEST', 'W8MSC'), isTrue);
    expect(engine.namesCall('VE3/w8msc 73', 'W8MSC'), isTrue);
    expect(engine.namesCall('KW8MSC de W1TEST', 'W8MSC'), isFalse);
    expect(engine.isCqCall('cq dx de W8MSC'), isTrue);
    expect(engine.isCqCall('W8MSC de W1TEST CQ?'), isFalse);
    expect(engine.isCqCall('CQD'), isFalse);
  }, skip: missing ? 'build $path first' : false);

  test('call signs with a slash (shared core)', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    expect(engine.headerCall('W8MSC/P'), 'W8MSC');
    expect(engine.headerCall('VE3/W8MSC'), 'W8MSC');
    expect(engine.headerCall('KH6/W1AW/P'), 'W1AW');
    expect(engine.headerCall('W1AW'), 'W1AW');
    expect(engine.headerCall('W8MSC//P'), '');
    expect(engine.sameStation('W8MSC', 'w8msc/p'), isTrue);
    expect(engine.sameStation('W8MSC', 'W1AW/4'), isFalse);
    expect(engine.sameStation('', ''), isFalse);
    expect(engine.namesCall('W8MSC de W1TEST', 'W8MSC/P'), isTrue);
    // settings.dart's own check agrees with the core's.
    for (final c in [
      'N0CALL',
      'DL1ABC 2',
      '',
      '   ',
      'TOOLONGCAL',
      'N0-CALL',
      'W8MSC/P',
      'VE3/W8MSC',
      'KH6/W1AW/P',
      'W1AW/4',
      'VE3/W8MSC/QRP',
      '/P',
      'W8MSC/',
      'W8MSC//P',
      'W8MSC /P',
      'VE3/W8MSCABCDE',
      'VE3/W8MSC/QRP/MM',
      'P/QRP',
      'ABCDEFGHIJ/P1',
      'A1/B2',
    ]) {
      expect(validCallSign(c), engine.validCall(c), reason: c);
    }
  }, skip: missing ? 'build $path first' : false);

  test('GGA sentence for the <GPS> macro (shared core)', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final gga = engine.formatGga(
      GpsPosition(
        latitude: 41 + 24.8963 / 60,
        longitude: -(81 + 51.6838 / 60),
        time: DateTime.utc(2026, 12, 21, 14, 30, 5, 250),
        altitude: 250,
        satellites: 8,
        hdop: 0.9,
      ),
    );
    expect(
      gga,
      startsWith(
        r'$GPGGA,143005.25,4124.8963,N,08151.6838,W,1,08,0.9,250.0,M,,M,,*',
      ),
    );
    final bare = engine.formatGga(
      GpsPosition(latitude: -33.5, longitude: 151.25, time: DateTime.utc(2026)),
    );
    expect(
      bare,
      startsWith(r'$GPGGA,000000.00,3330.0000,S,15115.0000,E,1,,,,M,,M,,*'),
    );
  }, skip: missing ? 'build $path first' : false);
}
