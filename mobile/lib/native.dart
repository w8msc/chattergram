// Dart side of native/chattergram_ffi.h: the modem and audio engine.

import 'dart:async';
import 'dart:convert';
import 'dart:ffi';
import 'dart:io' show Platform;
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
  audioSaved(7),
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
    this.summary = '',
    this.hints = const [],
    this.failed = false,
  });

  final EngineEventType type;
  final String callSign;
  final List<int> payload;
  final int mode;
  final double cfo;
  final int flippedBits;

  /// Why a reception did (not) decode (core/rx_diagnostics): one line of
  /// measurements, and the likely causes.
  final String summary;
  final List<String> hints;

  /// audioSaved: the recording is of a failed reception.
  final bool failed;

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
  @Array(256)
  external Array<Uint8> summary;
  @Array(1024)
  external Array<Uint8> hints;
  @Int32()
  external int failed;
}

/// Which receptions are recorded (cg_set_recording).
enum RecordingMode { off, failed, all }

/// The input level of the last 100 ms (cg_input_level).
/// A position fix for the `<GPS>` macro (see [ModemEngine.formatGga]).
class GpsPosition {
  const GpsPosition({
    required this.latitude,
    required this.longitude,
    required this.time,
    this.altitude,
    this.satellites,
    this.hdop,
  });

  final double latitude, longitude; // degrees, north and east positive
  final DateTime time; // of the fix
  final double? altitude; // metres above mean sea level, null if unknown
  final int? satellites;
  final double? hdop;
}

class InputLevel {
  const InputLevel(this.peakDbfs, this.rmsDbfs, this.clipping);

  final double peakDbfs;
  final double rmsDbfs;
  final bool clipping;

  /// -120 dBFS while muted after a transmission.
  bool get muted => peakDbfs <= -119;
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
    : start = l
          .lookupFunction<
            Int32 Function(Int32, Pointer<Utf8>, Pointer<Utf8>),
            int Function(int, Pointer<Utf8>, Pointer<Utf8>)
          >('cg_start_devices'),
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
      inputLevel = l
          .lookupFunction<
            Int32 Function(Pointer<Float>, Pointer<Float>),
            int Function(Pointer<Float>, Pointer<Float>)
          >('cg_input_level'),
      setRecording = l
          .lookupFunction<
            Void Function(Pointer<Utf8>, Int32, Int32, Int32),
            void Function(Pointer<Utf8>, int, int, int)
          >('cg_set_recording'),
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
      adifAppend = l
          .lookupFunction<
            Int32 Function(
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Int64,
              Int64,
              Pointer<Utf8>,
              Double,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Uint8>,
              Int32,
            ),
            int Function(
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              int,
              int,
              Pointer<Utf8>,
              double,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Utf8>,
              Pointer<Uint8>,
              int,
            )
          >('cg_adif_append'),
      adifBands = l
          .lookupFunction<
            Int32 Function(Pointer<Uint8>, Int32),
            int Function(Pointer<Uint8>, int)
          >('cg_adif_bands'),
      adifBand = l
          .lookupFunction<
            Int32 Function(Double, Pointer<Uint8>, Int32),
            int Function(double, Pointer<Uint8>, int)
          >('cg_adif_band'),
      bandPresets = l
          .lookupFunction<
            Int32 Function(Int32, Pointer<_CgPreset>, Int32),
            int Function(int, Pointer<_CgPreset>, int)
          >('cg_band_presets'),
      operatorNotice = l
          .lookupFunction<
            Int32 Function(Int32, Pointer<Uint8>, Int32),
            int Function(int, Pointer<Uint8>, int)
          >('cg_operator_notice'),
      operatorNoticeVersion = l
          .lookupFunction<Int32 Function(), int Function()>(
            'cg_operator_notice_version',
          ),
      gridInMessage = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Pointer<Uint8>, Int32),
            int Function(Pointer<Utf8>, Pointer<Uint8>, int)
          >('cg_grid_in_message'),
      namesCall = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Pointer<Utf8>),
            int Function(Pointer<Utf8>, Pointer<Utf8>)
          >('cg_names_call'),
      headerCall = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Pointer<Uint8>, Int32),
            int Function(Pointer<Utf8>, Pointer<Uint8>, int)
          >('cg_header_call'),
      sameStation = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>, Pointer<Utf8>),
            int Function(Pointer<Utf8>, Pointer<Utf8>)
          >('cg_same_station'),
      validCall = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>),
            int Function(Pointer<Utf8>)
          >('cg_valid_call'),
      formatGga = l
          .lookupFunction<
            Int32 Function(
              Double,
              Double,
              Int32,
              Double,
              Int32,
              Double,
              Int64,
              Pointer<Uint8>,
              Int32,
            ),
            int Function(
              double,
              double,
              int,
              double,
              int,
              double,
              int,
              Pointer<Uint8>,
              int,
            )
          >('cg_format_gga'),
      callAlert = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>),
            int Function(Pointer<Utf8>)
          >('cg_call_alert'),
      callAlertStop = l.lookupFunction<Void Function(), void Function()>(
        'cg_call_alert_stop',
      ),
      isCqCall = l
          .lookupFunction<
            Int32 Function(Pointer<Utf8>),
            int Function(Pointer<Utf8>)
          >('cg_is_cq_call'),
      demo = l
          .lookupFunction<
            Int32 Function(Int32, Pointer<Uint8>, Int32),
            int Function(int, Pointer<Uint8>, int)
          >('cg_demo');

  final int Function(int, Pointer<Utf8>, Pointer<Utf8>) start;
  final void Function() stop;
  final int Function(Pointer<Uint8>, int, Pointer<Utf8>, int, int, int)
  transmit;
  final void Function() abort;
  final int Function(Pointer<Float>, Pointer<Float>) inputLevel;
  final void Function(Pointer<Utf8>, int, int, int) setRecording;
  final int Function(Pointer<_CgEvent>) poll;
  final int Function(Pointer<Uint32>, Pointer<Uint64>) spectrogram;
  final int Function(Pointer<Uint8>, int, Pointer<Int32>, Pointer<Int32>, int)
  split;
  final int Function(
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Utf8>,
    int,
    int,
    Pointer<Utf8>,
    double,
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Utf8>,
    Pointer<Uint8>,
    int,
  )
  adifAppend;
  final int Function(Pointer<Uint8>, int) adifBands;
  final int Function(double, Pointer<Uint8>, int) adifBand;
  final int Function(Pointer<Utf8>, Pointer<Uint8>, int) gridInMessage;
  final int Function(Pointer<Utf8>, Pointer<Utf8>) namesCall;
  final int Function(Pointer<Utf8>, Pointer<Uint8>, int) headerCall;
  final int Function(Pointer<Utf8>, Pointer<Utf8>) sameStation;
  final int Function(Pointer<Utf8>) validCall;
  final int Function(
    double,
    double,
    int,
    double,
    int,
    double,
    int,
    Pointer<Uint8>,
    int,
  )
  formatGga;
  final int Function(Pointer<Utf8>) callAlert;
  final void Function() callAlertStop;
  final int Function(Pointer<Utf8>) isCqCall;
  final int Function(int, Pointer<_CgPreset>, int) bandPresets;
  final int Function(int, Pointer<Uint8>, int) operatorNotice;
  final int Function() operatorNoticeVersion;
  final int Function(int, Pointer<Uint8>, int) demo;
}

final class _CgPreset extends Struct {
  @Array(8)
  external Array<Uint8> band;
  @Double()
  external double mhz;
  @Int32()
  external int usb;
}

/// A ham frequency preset from the desktop app's band plans.
class FrequencyPreset {
  const FrequencyPreset(this.band, this.mhz, this.usb);

  final String band; // ADIF band, e.g. "2m"
  final double mhz; // FM channel or USB dial frequency
  final bool usb;

  String get mode => usb ? 'USB' : 'FM';
}

/// The operator's responsibility notice shown at first start, from the
/// desktop app's core so both show the same words.
class OperatorNotice {
  const OperatorNotice({
    required this.version,
    required this.title,
    required this.intro,
    required this.points,
    required this.closing,
  });

  /// Raised when the wording changes: everyone is asked again.
  final int version;
  final String title;
  final String intro;
  final List<String> points;
  final String closing;
}

/// The sample station and conversation for screenshots, from the desktop
/// app's core so both show the same QSO.
class DemoScene {
  const DemoScene({
    required this.myCall,
    required this.myGrid,
    required this.band,
    required this.freqMhz,
    required this.otherCall,
    required this.otherGrid,
    required this.draft,
    required this.messages,
  });

  final String myCall;
  final String myGrid;
  final String band; // ADIF band, e.g. "2m"
  final double freqMhz;
  final String otherCall;
  final String otherGrid;
  final String draft; // left in the transmit field
  final List<DemoMessage> messages; // oldest first
}

class DemoMessage {
  const DemoMessage(this.kind, this.call, this.info, this.text, this.ago);

  final String kind; // R received, S sent, I info
  final String call;
  final String info;
  final String text;
  final Duration ago;
}

/// One QSO for the ADIF log (ham), as the desktop app writes it.
class AdifRecord {
  AdifRecord({
    required this.call,
    required this.stationCallsign,
    required this.timeOn,
    this.timeOff,
    this.band = '',
    this.freqMhz = 0,
    this.myGrid = '',
    this.grid = '',
    this.rstSent = '',
    this.rstRcvd = '',
    this.comment = '',
  });

  final String call;
  final String stationCallsign;
  final DateTime timeOn; // UTC
  final DateTime? timeOff;
  final String band; // ADIF band, e.g. "2m"; empty = from freqMhz
  final double freqMhz; // 0 = unknown
  final String myGrid;
  final String grid;
  final String rstSent;
  final String rstRcvd;
  final String comment;
}

/// The native engine. Events are polled every 20 ms and delivered on [events].
class ModemEngine {
  ModemEngine({DynamicLibrary? library})
    : _lib = _Lib(library ?? _openLibrary());

  /// Android loads the shared library from the APK; on iOS the native code
  /// is linked into the app itself (tools/build-ios-native.sh).
  static DynamicLibrary _openLibrary() => Platform.isIOS
      ? DynamicLibrary.process()
      : DynamicLibrary.open('libchattergram_ffi.so');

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

  /// Starts (or restarts) the engine. [input] and [output] are device names
  /// as engineDeviceName() makes them; empty = the system's choice.
  bool start({int rate = 48000, String input = '', String output = ''}) {
    _timer?.cancel();
    final i = input.toNativeUtf8(), o = output.toNativeUtf8();
    final int r;
    try {
      r = _lib.start(rate, i, o);
    } finally {
      calloc.free(i);
      calloc.free(o);
    }
    if (r != 0) return false;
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

  final Pointer<Float> _peak = calloc<Float>(), _rms = calloc<Float>();

  /// The input level now; null if the engine is not running.
  InputLevel? inputLevel() {
    final clip = _lib.inputLevel(_peak, _rms);
    if (clip < 0) return null;
    return InputLevel(_peak.value, _rms.value, clip == 1);
  }

  /// Records receptions ([mode]) to WAV files in [dir]; the oldest are
  /// deleted beyond [maxFiles] recordings or [maxMegabytes]. An empty
  /// [dir] turns it off.
  void setRecording(
    String dir,
    RecordingMode mode, {
    int maxFiles = 200,
    int maxMegabytes = 100,
  }) {
    final d = dir.toNativeUtf8();
    try {
      _lib.setRecording(d, mode.index, maxFiles, maxMegabytes);
    } finally {
      calloc.free(d);
    }
  }

  /// Appends [r] to the ADIF log at [path] (created with a header if new).
  /// Returns null, or the reason it failed.
  String? adifAppend(String path, AdifRecord r, String programVersion) {
    final allocated = <Pointer<Utf8>>[];
    Pointer<Utf8> s(String v) {
      final p = v.toNativeUtf8();
      allocated.add(p);
      return p;
    }

    final error = calloc<Uint8>(256);
    try {
      final rc = _lib.adifAppend(
        s(path),
        s(r.call),
        s(r.stationCallsign),
        r.timeOn.toUtc().millisecondsSinceEpoch ~/ 1000,
        r.timeOff == null
            ? 0
            : r.timeOff!.toUtc().millisecondsSinceEpoch ~/ 1000,
        s(r.band),
        r.freqMhz,
        s(r.myGrid),
        s(r.grid),
        s(r.rstSent),
        s(r.rstRcvd),
        s(r.comment),
        s(programVersion),
        error,
        256,
      );
      return rc == 0 ? null : error.cast<Utf8>().toDartString();
    } finally {
      allocated.forEach(calloc.free);
      calloc.free(error);
    }
  }

  /// ADIF VHF/UHF band names, lowest first, e.g. ["8m", "6m", ..., "2m"].
  late final List<String> adifBands = () {
    final out = calloc<Uint8>(512);
    try {
      _lib.adifBands(out, 512);
      return out.cast<Utf8>().toDartString().split(' ');
    } finally {
      calloc.free(out);
    }
  }();

  /// The ADIF band a frequency is in, e.g. "2m" for 145.5; '' if none.
  String adifBand(double mhz) {
    final out = calloc<Uint8>(16);
    try {
      _lib.adifBand(mhz, out, 16);
      return out.cast<Utf8>().toDartString();
    } finally {
      calloc.free(out);
    }
  }

  /// The grid square a received message reports ("..., grid EN82"), from
  /// core/adif (the same rule as the desktop); empty if there is none.
  String gridInMessage(String text) {
    final t = text.toNativeUtf8();
    final out = calloc<Uint8>(16);
    try {
      _lib.gridInMessage(t, out, 16);
      return out.cast<Utf8>().toDartString();
    } finally {
      calloc.free(t);
      calloc.free(out);
    }
  }

  /// The call a transmission's header carries for [callSign]: its base call
  /// when it has a slash (W8MSC for W8MSC/P), from core/modem; empty if the
  /// call is invalid.
  String headerCall(String callSign) {
    final c = callSign.toNativeUtf8();
    final out = calloc<Uint8>(16);
    try {
      _lib.headerCall(c, out, 16);
      return out.cast<Utf8>().toDartString();
    } finally {
      calloc.free(c);
      calloc.free(out);
    }
  }

  /// The NMEA 0183 GGA sentence for a position, for the `<GPS>` macro, from
  /// core/nmea (the same as the desktop makes from the computer's location).
  String formatGga(GpsPosition p) {
    final out = calloc<Uint8>(128);
    try {
      _lib.formatGga(
        p.latitude,
        p.longitude,
        p.altitude == null ? 0 : 1,
        p.altitude ?? 0,
        p.satellites ?? -1,
        p.hdop ?? -1,
        p.time.toUtc().millisecondsSinceEpoch,
        out,
        128,
      );
      return out.cast<Utf8>().toDartString();
    } finally {
      calloc.free(out);
    }
  }

  /// True if both calls name the same station as a header shows it
  /// (W8MSC, W8MSC/P, VE3/W8MSC), from core/modem.
  bool sameStation(String a, String b) {
    final x = a.toNativeUtf8();
    final y = b.toNativeUtf8();
    try {
      return _lib.sameStation(x, y) != 0;
    } finally {
      calloc.free(x);
      calloc.free(y);
    }
  }

  /// The core's own call sign check; [validCallSign] in settings.dart
  /// mirrors it for code that runs without the native library.
  bool validCall(String callSign) {
    final c = callSign.toNativeUtf8();
    try {
      return _lib.validCall(c) != 0;
    } finally {
      calloc.free(c);
    }
  }

  /// True if a received message names [callSign] (also W8MSC/P,
  /// VE3/W8MSC), from core/call_alert (the same rule as the desktop).
  bool namesCall(String text, String callSign) {
    final t = text.toNativeUtf8();
    final c = callSign.toNativeUtf8();
    try {
      return _lib.namesCall(t, c) != 0;
    } finally {
      calloc.free(t);
      calloc.free(c);
    }
  }

  /// Plays the call-sign ding on [device] (`aaudio:<id>`); false if it
  /// could not be opened. Call [stopCallAlert] once it has played.
  bool playCallAlert(String device) {
    final d = device.toNativeUtf8();
    try {
      return _lib.callAlert(d) == 0;
    } finally {
      calloc.free(d);
    }
  }

  void stopCallAlert() => _lib.callAlertStop();

  /// True for a general call starting with the word CQ ("CQ CQ CQ de ...",
  /// "cq dx"), from core/adif (the same rule as the desktop).
  bool isCqCall(String text) {
    final t = text.toNativeUtf8();
    try {
      return _lib.isCqCall(t) != 0;
    } finally {
      calloc.free(t);
    }
  }

  /// The operator's responsibility notice (core/operator_notice).
  late final OperatorNotice operatorNotice = () {
    String part(int i) {
      final size = _lib.operatorNotice(i, nullptr, 0) + 1;
      final out = calloc<Uint8>(size);
      try {
        _lib.operatorNotice(i, out, size);
        return out.cast<Utf8>().toDartString();
      } finally {
        calloc.free(out);
      }
    }

    return OperatorNotice(
      version: _lib.operatorNoticeVersion(),
      title: part(0),
      intro: part(1),
      points: part(2).split('\n'),
      closing: part(3),
    );
  }();

  /// The screenshot demo (core/demo); see [DemoScene].
  DemoScene get demoScene {
    String part(int i) {
      final size = _lib.demo(i, nullptr, 0) + 1;
      final out = calloc<Uint8>(size);
      try {
        _lib.demo(i, out, size);
        return out.cast<Utf8>().toDartString();
      } finally {
        calloc.free(out);
      }
    }

    return DemoScene(
      myCall: part(0),
      myGrid: part(1),
      band: part(2),
      freqMhz: double.parse(part(3)),
      otherCall: part(4),
      otherGrid: part(5),
      draft: part(6),
      messages: [
        for (final line in part(7).split('\n'))
          if (line.split('\t') case [
            final kind,
            final call,
            final info,
            final text,
            final ago,
          ])
            DemoMessage(
              kind,
              call,
              info,
              text,
              Duration(seconds: int.parse(ago)),
            ),
      ],
    );
  }

  final _presetCache = <bool, List<FrequencyPreset>>{};

  /// Presets of the US (ARRL) or, with [iaru], the IARU Region 1 band plan:
  /// bands lowest first, FM before USB.
  List<FrequencyPreset> bandPresets({required bool iaru}) =>
      _presetCache.putIfAbsent(iaru, () {
        const max = 256;
        final out = calloc<_CgPreset>(max);
        try {
          final n = _lib.bandPresets(iaru ? 1 : 0, out, max);
          return [
            for (var i = 0; i < n && i < max; ++i)
              FrequencyPreset(
                _cString(out[i].band, 8),
                out[i].mhz,
                out[i].usb != 0,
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
          summary: _cString(e.summary, 256),
          hints: _cString(
            e.hints,
            1024,
          ).split('\n').where((h) => h.isNotEmpty).toList(),
          failed: e.failed != 0,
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
