// Tests of the native library through dart:ffi, using the desktop build of
// libchattergram_ffi (cmake -S mobile/native -B build-ffi). Skipped when it
// hasn't been built.

import 'dart:ffi';
import 'dart:io';

import 'package:chattergram/native.dart';
import 'package:chattergram/settings.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  const path = '../build-ffi/libchattergram_ffi.so';
  final missing = !File(path).existsSync();

  test('FRS and GMRS channels', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final frs = engine.channels(gmrs: false);
    final gmrs = engine.channels(gmrs: true);
    expect(frs.length, 22);
    expect(gmrs.length, 30);
    expect(frs.first.name, '1');
    expect(frs.first.mhz, closeTo(462.5625, 1e-6));
    expect(frs[7].mhz, closeTo(467.5625, 1e-6));
    expect(frs[7].maxWatts, 0.5);
    expect(frs.any((c) => c.repeater), isFalse);
    final r20 = gmrs.firstWhere((c) => c.name == '20R');
    expect(r20.repeater, isTrue);
    expect(r20.mhz, closeTo(462.675, 1e-6));
    expect(r20.txMhz, closeTo(467.675, 1e-6));
    expect(r20.maxWatts, 50);
  }, skip: missing ? 'build $path first' : false);

  test('split matches the desktop rules', () {
    final engine = ModemEngine(library: DynamicLibrary.open(path));
    final parts = engine.split('word ' * 60);
    expect(parts.length, 2);
    expect(parts.first.length, lessThanOrEqualTo(payloadMax));
  }, skip: missing ? 'build $path first' : false);

  test('each service keeps its own channel', () {
    final s = Settings()..service = RadioService.gmrs;
    s.channel = '20R';
    s.service = RadioService.frs;
    expect(s.channel, '');
    s.channel = '3';
    s.service = RadioService.gmrs;
    expect(s.channel, '20R');
    s.service = RadioService.ham;
    s.channel = '5';
    expect(s.channel, '', reason: 'ham uses bands, not channels');
  });
}
