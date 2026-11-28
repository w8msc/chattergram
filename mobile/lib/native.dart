// Dart side of native/chattergram_ffi.h: the modem and audio engine.

import 'dart:async';
import 'dart:convert';
import 'dart:ffi';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';

const int payloadMax = 170;
const int spectrogramWidth = 360;
const int spectrogramHeight = 128;

enum EngineEventType {
  sync(0),
  received(1),
  decodeFailed(2),
  ping(3),
  unsupported(4),
  preambleFail(5),
  heapError(6),
  txStarted(100),
  txEnded(101),
  listening(102),
  notice(103),
  error(104);

  const EngineEventType(this.code);
  final int code;

  static EngineEventType? fromCode(int code) {
    for (final t in values) {
      if (t.code == code) return t;
    }
    return null;
  }
}

class EngineEvent {
  EngineEvent(
    this.type, {
    this.callSign = '',
    this.payload = const [],
    this.mode = 0,
    this.cfo = 0,
    this.flippedBits = 0,
  });

  final EngineEventType type;
  final String callSign;
  final List<int> payload;
  final int mode;
  final double cfo;
  final int flippedBits;

  String get text => utf8.decode(payload, allowMalformed: true);
}

final class _CgEvent extends Struct {
  @Int32()
  external int type;
  @Int32()
  external int mode;
  @Int32()
  external int flippedBits;
  @Int32()
  external int payloadLen;
  @Float()
  external double cfo;
  @Array(16)
  external Array<Uint8> callSign;
  @Array(256)
  external Array<Uint8> payload;
}

String _cString(Array<Uint8> a, int max) {
  final bytes = <int>[];
  for (var i = 0; i < max && a[i] != 0; ++i) {
    bytes.add(a[i]);
  }
  return utf8.decode(bytes, allowMalformed: true);
}

class _Lib {
  _Lib(DynamicLibrary l)
    : start = l.lookupFunction<Int32 Function(Int32), int Function(int)>(
        'cg_start',
      ),
      stop = l.lookupFunction<Void Function(), void Function()>('cg_stop'),
      transmit = l
          .lookupFunction<
            Int32 Function(
              Pointer<Uint8>,
              Int32,
              Pointer<Utf8>,
              Int32,
              Int32,
              Int32,
            ),
            int Function(Pointer<Uint8>, int, Pointer<Utf8>, int, int, int)
          >('cg_transmit'),
      abort = l.lookupFunction<Void Function(), void Function()>('cg_abort'),
      poll = l
          .lookupFunction<
            Int32 Function(Pointer<_CgEvent>),
            int Function(Pointer<_CgEvent>)
          >('cg_poll'),
      spectrogram = l
          .lookupFunction<
            Int32 Function(Pointer<Uint32>, Pointer<Uint64>),
            int Function(Pointer<Uint32>, Pointer<Uint64>)
          >('cg_spectrogram'),
      split = l
          .lookupFunction<
            Int32 Function(
              Pointer<Uint8>,
              Int32,
              Pointer<Int32>,
              Pointer<Int32>,
              Int32,
            ),
            int Function(
              Pointer<Uint8>,
              int,
              Pointer<Int32>,
              Pointer<Int32>,
              int,
            )
          >('cg_split'),
      channels = l
          .lookupFunction<
            Int32 Function(Int32, Pointer<_CgChannel>, Int32),
            int Function(int, Pointer<_CgChannel>, int)
          >('cg_channels');

  final int Function(int) start;
  final void Function() stop;
  final int Function(Pointer<Uint8>, int, Pointer<Utf8>, int, int, int)
  transmit;
  final void Function() abort;
  final int Function(Pointer<_CgEvent>) poll;
  final int Function(Pointer<Uint32>, Pointer<Uint64>) spectrogram;
  final int Function(Pointer<Uint8>, int, Pointer<Int32>, Pointer<Int32>, int)
  split;
  final int Function(int, Pointer<_CgChannel>, int) channels;
}

final class _CgChannel extends Struct {
  @Array(8)
  external Array<Uint8> name;
  @Double()
  external double mhz;
  @Double()
  external double txMhz;
  @Double()
  external double maxWatts;
}

/// An FRS or GMRS channel (US), as in the desktop app's Channel dropdown.
class RadioChannel {
  const RadioChannel(this.name, this.mhz, this.txMhz, this.maxWatts);

  final String name; // "1".."22", "15R".."22R"
  final double mhz; // receive, and transmit on simplex channels
  final double txMhz; // transmit (differs on repeater channels)
  final double maxWatts;

  bool get repeater => txMhz != mhz;
}

/// The native engine. Events are polled every 20 ms and delivered on [events].
class ModemEngine {
  ModemEngine({DynamicLibrary? library})
    : _lib = _Lib(library ?? DynamicLibrary.open('libchattergram_ffi.so'));

  final _Lib _lib;
  final _events = StreamController<EngineEvent>.broadcast();
  final _spectrogram = StreamController<Uint8List>.broadcast();
  Timer? _timer;
  final Pointer<_CgEvent> _event = calloc<_CgEvent>();
  final Pointer<Uint32> _pixels = calloc<Uint32>(
    spectrogramWidth * spectrogramHeight,
  );
  final Pointer<Uint64> _serial = calloc<Uint64>();

  Stream<EngineEvent> get events => _events.stream;

  /// Waterfall frames, spectrogramWidth x spectrogramHeight BGRA bytes.
  Stream<Uint8List> get spectrogram => _spectrogram.stream;

  bool start({int rate = 48000}) {
    if (_lib.start(rate) != 0) return false;
    _timer = Timer.periodic(const Duration(milliseconds: 20), (_) => _poll());
    return true;
  }

  void stop() {
    _timer?.cancel();
    _timer = null;
    _lib.stop();
  }

  /// Queues one transmission; empty [payload] sends a ping.
  bool transmit(
    List<int> payload,
    String callSign, {
    int carrier = 1500,
    int noiseSymbols = 6,
    bool fancyHeader = false,
  }) {
    final p = calloc<Uint8>(payload.isEmpty ? 1 : payload.length);
    final c = callSign.toNativeUtf8();
    try {
      p.asTypedList(payload.length).setAll(0, payload);
      return _lib.transmit(
            p,
            payload.length,
            c,
            carrier,
            noiseSymbols,
            fancyHeader ? 1 : 0,
          ) ==
          0;
    } finally {
      calloc.free(p);
      calloc.free(c);
    }
  }

  void abort() => _lib.abort();

  final _channelCache = <bool, List<RadioChannel>>{};

  /// FRS channels 1-22, or for [gmrs] also the repeater channels 15R-22R.
  List<RadioChannel> channels({required bool gmrs}) =>
      _channelCache.putIfAbsent(gmrs, () {
        const max = 64;
        final out = calloc<_CgChannel>(max);
        try {
          final n = _lib.channels(gmrs ? 1 : 0, out, max);
          return [
            for (var i = 0; i < n && i < max; ++i)
              RadioChannel(
                _cString(out[i].name, 8),
                out[i].mhz,
                out[i].txMhz,
                out[i].maxWatts,
              ),
          ];
        } finally {
          calloc.free(out);
        }
      });

  /// Splits text into transmissions of at most [payloadMax] bytes, as the
  /// desktop app does: after a newline, else at a space, never inside a
  /// UTF-8 sequence.
  List<List<int>> split(String text) {
    final bytes = utf8.encode(text);
    if (bytes.isEmpty) return [];
    final p = calloc<Uint8>(bytes.length);
    final max = bytes.length ~/ 64 + 4;
    final starts = calloc<Int32>(max), lengths = calloc<Int32>(max);
    try {
      p.asTypedList(bytes.length).setAll(0, bytes);
      final n = _lib.split(p, bytes.length, starts, lengths, max);
      return [
        for (var i = 0; i < n && i < max; ++i)
          bytes.sublist(starts[i], starts[i] + lengths[i]),
      ];
    } finally {
      calloc.free(p);
      calloc.free(starts);
      calloc.free(lengths);
    }
  }

  void _poll() {
    while (_lib.poll(_event) == 1) {
      final e = _event.ref;
      final type = EngineEventType.fromCode(e.type);
      if (type == null) continue;
      final payload = <int>[
        for (var i = 0; i < e.payloadLen; ++i) e.payload[i],
      ];
      _events.add(
        EngineEvent(
          type,
          callSign: _cString(e.callSign, 16),
          payload: payload,
          mode: e.mode,
          cfo: e.cfo,
          flippedBits: e.flippedBits,
        ),
      );
    }
    if (_spectrogram.hasListener && _lib.spectrogram(_pixels, _serial) == 1) {
      // 0xAARRGGBB words are B, G, R, A bytes in memory (little endian).
      _spectrogram.add(
        Uint8List.fromList(
          _pixels.cast<Uint8>().asTypedList(
            spectrogramWidth * spectrogramHeight * 4,
          ),
        ),
      );
    }
  }
}
