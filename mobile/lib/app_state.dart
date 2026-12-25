// Everything behind the screens: messages, the send queue, the message log
// and the transmit lock. Mirrors the desktop main window's logic.

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:path_provider/path_provider.dart';

import 'audio_devices.dart';
import 'macros.dart';
import 'native.dart';
import 'phone_gps.dart';
import 'settings.dart';
import 'version.dart';

enum MessageKind { received, sent, info }

class ChatMessage {
  ChatMessage(this.kind, this.call, this.info, [this.text = ''])
    : time = DateTime.now();

  /// A message from [time], e.g. the screenshot demo's.
  ChatMessage.at(this.time, this.kind, this.call, this.info, [this.text = '']);

  final MessageKind kind;
  final String call;

  /// "Received", "Transmitted (1/2)", "Received a ping from W1AW", ...
  final String info;
  final String text;
  final DateTime time;
}

class _Outgoing {
  _Outgoing(this.payload, this.call, this.info);

  final List<int> payload; // empty = ping
  final String call;
  final String info;
}

/// Same line format as the desktop app's chattergram-messages.txt.
String messageLogLine(ChatMessage m) {
  final t = m.time.toUtc();
  String two(int n) => n.toString().padLeft(2, '0');
  final stamp =
      '${t.year}-${two(t.month)}-${two(t.day)} ${two(t.hour)}:${two(t.minute)}:${two(t.second)}Z';
  final info = m.info.replaceAll('\n', '\n    ');
  var line = '$stamp  ${m.call.isEmpty ? '-' : m.call}  $info';
  if (m.text.isNotEmpty) {
    line +=
        ': ${m.text.replaceAll('\r\n', '\n').replaceAll('\r', '\n').replaceAll('\n', '\n    ')}';
  }
  return '$line\n';
}

class AppState extends ChangeNotifier {
  AppState(
    this.settings,
    this.engine, {
    AudioDevices? audioDevices,
    PhoneGps? phoneGps,
  }) : audioDevices = audioDevices ?? AudioDevices(),
       phoneGps = phoneGps ?? GeolocatorGps() {
    _subscription = engine.events.listen(_onEvent);
    _deviceChanges = this.audioDevices.changes.listen((_) {
      // A chosen device was plugged in or removed: reopen with its new id
      // (or report it missing).
      if (engineStarted &&
          (settings.inputDevice.isNotEmpty ||
              settings.outputDevice.isNotEmpty)) {
        startEngine();
      }
    });
  }

  final AudioDevices audioDevices;
  StreamSubscription<void>? _deviceChanges;

  /// The phone's position for `<GPS>`; used only while a macro has the tag.
  final PhoneGps phoneGps;
  bool _gpsWanted = false;
  GpsPosition? _gpsFix;
  String _gpsStatus = '';

  /// A fix older than this is not current (kGpsMaxAgeSeconds in
  /// core/nmea.hh, the same on the desktop).
  static const gpsMaxAge = Duration(seconds: 30);

  /// Starts the phone's location while some macro uses `<GPS>`, and stops it
  /// when none does.
  Future<void> updateGps() async {
    final want = settings.macros.any((m) => usesGpsTag(m.text));
    if (want == _gpsWanted) return;
    _gpsWanted = want;
    _gpsFix = null;
    if (!want) {
      _gpsStatus = '';
      await phoneGps.stop();
      return;
    }
    _gpsStatus = 'waiting for a position';
    final error = await phoneGps.start((p) {
      _gpsFix = p;
      _gpsStatus = '';
    });
    if (error != null && _gpsWanted) _gpsStatus = error;
  }

  /// The current position as a GGA sentence, or empty (see [gpsStatus]).
  String get currentGga {
    final f = _gpsFix;
    if (!_gpsWanted || f == null) return '';
    if (DateTime.now().difference(f.time) > gpsMaxAge) return '';
    return engine.formatGga(f);
  }

  /// Why [currentGga] is empty, e.g. "location access was denied".
  String get gpsStatus {
    if (currentGga.isNotEmpty) return '';
    if (!_gpsWanted) return 'GPS is off';
    if (_gpsStatus.isNotEmpty) return _gpsStatus;
    return _gpsFix == null
        ? 'waiting for a position'
        : 'the position is out of date';
  }

  /// The engine runs (it was started after the microphone was granted).
  bool engineStarted = false;
  (String, String)? _startedDevices;

  /// Starts or restarts the engine with the audio devices from Settings.
  Future<bool> startEngine() async {
    // Not awaited: the folder only matters once something fails, and the
    // engine keeps it for restarts.
    unawaited(applyRecording());
    final devices = await audioDevices.list();
    listening = false;
    _startedDevices = (settings.inputDevice, settings.outputDevice);
    unawaited(updateGps());
    engineStarted = engine.start(
      input: engineDeviceName(settings.inputDevice, devices, input: true),
      output: engineDeviceName(settings.outputDevice, devices, input: false),
    );
    notifyListeners();
    return engineStarted;
  }

  /// Where receptions are recorded in debugging mode.
  Future<Directory> recordingsDir() async {
    final dir = await getApplicationDocumentsDirectory();
    return Directory('${dir.path}/Recordings');
  }

  /// The recordings of receptions, newest first.
  Future<List<File>> recordings() async {
    final dir = await recordingsDir();
    if (!await dir.exists()) return [];
    final files = await dir
        .list()
        .where((f) => f is File && f.path.endsWith('.wav'))
        .cast<File>()
        .toList();
    files.sort((a, b) => b.path.compareTo(a.path));
    return files;
  }

  Future<void> applyRecording() async {
    var dir = '';
    try {
      if (settings.debugMode && settings.recordMode != RecordingMode.off) {
        dir = (await recordingsDir()).path;
      }
    } catch (_) {
      // No documents folder (tests): don't record.
    }
    engine.setRecording(
      dir,
      settings.recordMode,
      maxFiles: settings.maxRecordings,
      maxMegabytes: settings.maxMegabytes,
    );
  }

  void stopEngine() {
    engine.stop();
    engineStarted = false;
  }

  /// The saved light/dark choice. Separate from this notifier so that only
  /// a change of appearance rebuilds the whole app.
  late final appearance = ValueNotifier<Appearance>(settings.appearance);

  // ---- Ham: band and frequency (main screen), QSO logging (ADIF) ----

  /// Presets of the ham band plan chosen in Settings.
  List<FrequencyPreset> get presets =>
      engine.bandPresets(iaru: settings.iaruPlan);

  /// Bands of the plan, lowest first.
  List<String> get bands => [
    for (final p in presets)
      if (p == presets.firstWhere((q) => q.band == p.band)) p.band,
  ];

  /// Sets the band (and frequency, if given) logged as BAND and FREQ.
  Future<void> setBandAndFrequency(
    String band,
    double mhz, {
    String? mode,
  }) async {
    settings
      ..band = band
      ..freqMhz = mhz;
    await settings.save();
    setStatus(
      mhz > 0
          ? 'Set your radio to ${formatMhz(mhz)} MHz${mode == null ? '' : ' $mode'}'
          : band.isEmpty
          ? 'No band set'
          : 'Band: $band',
    );
  }

  /// The QSO being worked (ham): start and end time in UTC, filled in as
  /// messages are exchanged with [otherCall], like the desktop's QSO row.
  DateTime? qsoStart, qsoEnd;
  String theirGrid = '', comment = '';

  void touchQso() {
    if (otherCall.isEmpty) return;
    final now = DateTime.now().toUtc();
    qsoStart ??= now;
    qsoEnd = now;
    notifyListeners();
  }

  void clearQso() {
    qsoStart = qsoEnd = null;
    theirGrid = comment = '';
    otherCall = '';
    notifyListeners();
  }

  Future<File> adifFile() async {
    final dir = await getApplicationDocumentsDirectory();
    return File('${dir.path}/chattergram.adif');
  }

  /// Writes the QSO to the ADIF log and clears it. Returns null, or why it
  /// could not be logged.
  Future<String?> logQso({
    required String call,
    required DateTime start, // UTC
    required DateTime end, // UTC
    String grid = '',
    String comment = '',
  }) async {
    if (!validCallSign(call)) return "Enter the other station's call sign";
    if (grid.isNotEmpty && !validTheirGrid(grid)) {
      return 'Their grid square needs 2, 4 or 6 characters, e.g. JO62qm';
    }
    // A start typed in the future: the QSO can't end before it began.
    if (end.isBefore(start)) end = start;
    final file = await adifFile();
    final error = engine.adifAppend(
      file.path,
      AdifRecord(
        call: call,
        stationCallsign: settings.callSign,
        timeOn: start,
        timeOff: end,
        band: settings.band,
        freqMhz: settings.freqMhz,
        myGrid: settings.grid,
        grid: grid.isEmpty ? '' : normalizeGrid(grid),
        comment: comment.trim(),
      ),
      appVersion,
    );
    if (error != null) return 'ADIF log: $error';
    String hm(DateTime t) =>
        '${t.hour.toString().padLeft(2, '0')}:${t.minute.toString().padLeft(2, '0')}';
    final d = start.toIso8601String().substring(0, 10);
    final span = '$d ${hm(start)}-${hm(end)} UTC';
    _log(MessageKind.info, call, 'QSO logged, $span');
    setStatus('Logged QSO with $call, $span');
    clearQso();
    return null;
  }

  static const queueGap = Duration(milliseconds: 750);
  static const statusTimeout = Duration(seconds: 10);

  final Settings settings;
  final ModemEngine engine;
  late final StreamSubscription<EngineEvent> _subscription;

  final List<ChatMessage> messages = [];
  final List<_Outgoing> _queue = [];
  bool transmitting = false;
  bool listening = false;
  String otherCall = '';
  String lastMessage = '';
  String status = '';
  Timer? _statusTimer;
  Timer? _gapTimer;
  File? _logFile;

  int get queued => _queue.length;
  bool get busy => transmitting || (_gapTimer?.isActive ?? false);

  Future<File> messageLogFile() async {
    if (_logFile != null) return _logFile!;
    final dir = await getApplicationDocumentsDirectory();
    return _logFile = File('${dir.path}/chattergram-messages.txt');
  }

  void setStatus(String text) {
    status = text;
    _statusTimer?.cancel();
    _statusTimer = Timer(statusTimeout, () {
      status = '';
      notifyListeners();
    });
    notifyListeners();
  }

  void setOtherCall(String call) {
    otherCall = call.trim().toUpperCase();
    notifyListeners();
  }

  /// A caller chosen from a received message: a new caller starts the QSO
  /// now (UTC); choosing the same one again keeps the start already set.
  /// Choosing the header's W1AW keeps a W1AW/4 typed for the same station.
  void selectCaller(String call) {
    final c = call.trim().toUpperCase();
    final newStation = !engine.sameStation(c, otherCall);
    if (newStation || qsoStart == null) {
      qsoStart = DateTime.now().toUtc();
      qsoEnd = null;
    }
    if (newStation || c.contains('/')) {
      setOtherCall(c);
    } else {
      notifyListeners();
    }
  }

  Future<void> saveSettings() async {
    _alertSkipNoted = false;
    await settings.save();
    unawaited(updateGps()); // macros may have gained or lost <GPS>
    unawaited(applyRecording());
    if (engineStarted &&
        (settings.inputDevice, settings.outputDevice) != _startedDevices) {
      await startEngine();
    }
    appearance.value = settings.appearance;
    notifyListeners();
  }

  void _log(MessageKind kind, String call, String info, [String text = '']) {
    final m = ChatMessage(kind, call, info, text);
    messages.add(m);
    if (messages.length > 500) messages.removeAt(0);
    notifyListeners();
    messageLogFile()
        .then(
          (f) => f.writeAsString(
            messageLogLine(m),
            mode: FileMode.append,
            encoding: utf8,
          ),
        )
        .catchError((Object e) {
          setStatus('Cannot write message log: $e');
          return File('');
        });
  }

  bool _canTransmit() {
    if (settings.stationComplete) return true;
    setStatus(
      'Transmit locked: set your ${settings.stationMissing.join(' and ')} in Settings',
    );
    return false;
  }

  /// Queues text, split into several transmissions if it is too long.
  bool sendText(String text) {
    if (text.trim().isEmpty || !_canTransmit()) return false;
    final parts = engine.split(text);
    for (var i = 0; i < parts.length; ++i) {
      final info = parts.length == 1
          ? 'Transmitted'
          : 'Transmitted (${i + 1}/${parts.length})';
      _queue.add(_Outgoing(parts[i], settings.callSign, info));
    }
    _kick();
    return true;
  }

  void sendPing() {
    if (!_canTransmit()) return;
    _queue.add(_Outgoing(const [], settings.callSign, 'Sent ping'));
    _kick();
  }

  void stopAll() {
    final had = _queue.isNotEmpty;
    _queue.clear();
    _gapTimer?.cancel();
    if (transmitting) {
      engine.abort();
    } else if (had) {
      setStatus('Queue dropped');
    }
    notifyListeners();
  }

  void _kick() {
    if (!transmitting && !(_gapTimer?.isActive ?? false)) _sendNext();
    notifyListeners();
  }

  void _sendNext() {
    if (transmitting || _queue.isEmpty) return;
    if (!settings.stationComplete) {
      _queue.clear();
      notifyListeners();
      return;
    }
    final o = _queue.removeAt(0);
    _log(
      MessageKind.sent,
      o.call,
      o.info,
      utf8.decode(o.payload, allowMalformed: true),
    );
    // Calling CQ starts a new contact: forget the last station's call.
    if (o.call == settings.callSign &&
        engine.isCqCall(utf8.decode(o.payload, allowMalformed: true))) {
      otherCall = '';
    }
    // Our own messages to the other station move the QSO end time.
    if (o.payload.isNotEmpty && o.call == settings.callSign) touchQso();
    // Set right away so a second tap can't race the engine's confirmation.
    transmitting = true;
    if (!engine.transmit(
      o.payload,
      o.call,
      carrier: settings.carrier,
      noiseSymbols: settings.noiseSymbols,
      fancyHeader: settings.fancyHeader,
    )) {
      transmitting = false;
      setStatus('Cannot transmit');
    }
    notifyListeners();
  }

  /// Runs macro [index]. Returns the text to put into the message box, or
  /// null to leave it alone.
  String? runMacro(int index, String current) {
    final m = settings.macros[index];
    final r = expandMacro(
      m.text,
      MacroContext(
        myCall: settings.callSign,
        myGrid: settings.grid, // ham only
        theirCall: otherCall,
        lastMessage: lastMessage,
        gps: currentGga,
      ),
    );
    if (r.missing.isNotEmpty) {
      var why = 'Nothing to insert for ${r.missing.join(', ')}';
      // Say why there is no position: no fix yet, no permission, ...
      if (r.missing.contains('GPS') && gpsStatus.isNotEmpty) {
        why += ' ($gpsStatus)';
      }
      setStatus(why);
    }
    // After expanding, so <CALL> in the same macro still has the old call.
    if (r.resetQso) clearQso();
    var text = (r.clear ? '' : current) + r.text;
    if (r.ping) sendPing();
    if (r.transmit && sendText(text)) text = '';
    return text;
  }

  /// Sample station and conversation for screenshots (core/demo, the same
  /// as the desktop's --demo); only used in builds made with
  /// --dart-define=CHATTERGRAM_DEMO=true. Nothing is saved.
  void loadDemo() {
    demo = true;
    final d = engine.demoScene;
    settings
      ..callSign = d.myCall
      ..grid = d.myGrid
      ..band = d.band
      ..freqMhz = d.freqMhz;
    otherCall = d.otherCall;
    theirGrid = d.otherGrid;
    demoDraft = d.draft;
    final now = DateTime.now();
    const kinds = {
      'R': MessageKind.received,
      'S': MessageKind.sent,
      'I': MessageKind.info,
    };
    for (final m in d.messages) {
      final time = now.subtract(m.ago);
      messages.add(
        ChatMessage.at(time, kinds[m.kind]!, m.call, m.info, m.text),
      );
      if (m.kind == 'R' && m.call == d.otherCall) {
        lastMessage = m.text;
        qsoStart ??= time.toUtc();
        qsoEnd = time.toUtc();
      }
    }
    notifyListeners();
  }

  /// Text the demo leaves in the transmit field.
  String demoDraft = '';

  /// Showing the screenshot demo: decoded signals are not added.
  bool demo = false;

  void clearMessages() {
    messages.clear();
    notifyListeners();
  }

  void _onEvent(EngineEvent e) {
    String from() =>
        'From ${e.callSign} · mode ${e.mode} · CFO ${e.cfo.toStringAsFixed(1)} Hz';
    // Headers carry the base call: W8MSC/P is heard as W8MSC.
    void heard() {
      if (otherCall.isEmpty &&
          !engine.sameStation(e.callSign, settings.callSign)) {
        otherCall = e.callSign;
      }
      if (engine.sameStation(e.callSign, otherCall)) touchQso();
    }

    // The demo shows signals on the waterfall but keeps its sample
    // conversation: nothing decoded is added.
    const decoded = {
      EngineEventType.preambleFail,
      EngineEventType.sync,
      EngineEventType.unsupported,
      EngineEventType.ping,
      EngineEventType.decodeFailed,
      EngineEventType.received,
      EngineEventType.audioSaved,
    };
    // Why it did (not) decode: what happened, the measurements, the likely
    // causes (core/rx_diagnostics, the same text as on the desktop).
    // Only in debugging mode.
    final debug = settings.debugMode;
    final summary = debug ? e.summary : '';
    final hints = debug ? e.hints : const <String>[];
    String why(String what) =>
        [what, if (summary.isNotEmpty) summary, ...hints].join('\n');
    if (demo && decoded.contains(e.type)) return;
    switch (e.type) {
      case EngineEventType.txStarted:
        transmitting = true;
        setStatus('Transmitting');
      case EngineEventType.txEnded:
        transmitting = false;
        if (_queue.isNotEmpty) {
          _gapTimer = Timer(queueGap, () {
            _sendNext();
            notifyListeners();
          });
        }
        notifyListeners();
      case EngineEventType.listening:
        listening = true;
        notifyListeners();
      case EngineEventType.notice:
        setStatus(e.text);
      case EngineEventType.error:
        setStatus(e.text);
      case EngineEventType.preambleFail:
        setStatus('Preamble failure');
        if (debug) {
          _log(
            MessageKind.info,
            '',
            why(
              'Heard a signal, but its header (call sign and mode) did not decode',
            ),
          );
        }
      case EngineEventType.audioSaved:
        // Every reception may be recorded; only failed ones are worth a line.
        if (e.failed) {
          final name = e.text.split('/').last;
          _log(
            MessageKind.info,
            '',
            'Recorded the failed reception: $name (Menu → Share recordings)',
          );
        }
      case EngineEventType.sync:
        setStatus(from());
      case EngineEventType.unsupported:
        setStatus(from());
        _log(MessageKind.info, e.callSign, 'Mode ${e.mode} unsupported');
      case EngineEventType.ping:
        setStatus(from());
        heard();
        _log(
          MessageKind.info,
          e.callSign,
          'Received a ping from ${e.callSign}',
        );
      case EngineEventType.heapError:
        setStatus('Not enough memory');
      case EngineEventType.decodeFailed:
        _log(MessageKind.info, e.callSign, why('Decoding failed'));
      case EngineEventType.received:
        final flips = e.flippedBits == 1
            ? '1 bit flip corrected'
            : '${e.flippedBits} bit flips corrected';
        setStatus(summary.isEmpty ? flips : '$summary · $flips');
        final text = e.text.trim();
        lastMessage = text;
        heard();
        // The other station's own report of its grid ("grid EN82") fills
        // their grid square, replacing what was there.
        if (engine.sameStation(e.callSign, otherCall)) {
          final grid = engine.gridInMessage(text);
          if (grid.isNotEmpty && grid != theirGrid) {
            theirGrid = grid;
            setStatus('Their grid: $grid');
          }
        }
        // Leading spaces stay in the message: ASCII art needs them.
        _log(MessageKind.received, e.callSign, 'Received', e.text.trimRight());
        if (hints.isNotEmpty) {
          _log(MessageKind.info, e.callSign, hints.join('\n'));
        }
        if (settings.callAlert &&
            !engine.sameStation(e.callSign, settings.callSign) &&
            engine.namesCall(text, settings.callSign)) {
          _playCallAlert();
        }
    }
  }

  bool _alertSkipNoted = false;
  Timer? _alertTimer;

  /// The call-sign ding, on the phone's built-in speaker. Never on the
  /// output to the radio: it would go out on the air.
  Future<void> _playCallAlert() async {
    if (settings.outputDevice == 'builtin:') {
      if (!_alertSkipNoted) {
        _log(
          MessageKind.info,
          '',
          'Your call sign was received. The ding did not play because the '
              'phone speaker is the output to the radio.',
        );
      }
      _alertSkipNoted = true;
      return;
    }
    final devices = await audioDevices.list();
    final speaker = devices.where((d) => !d.input && d.key == 'builtin:');
    if (speaker.isEmpty) return;
    if (!engine.playCallAlert('aaudio:${speaker.first.id}')) return;
    _alertTimer?.cancel();
    _alertTimer = Timer(
      const Duration(milliseconds: 1500),
      engine.stopCallAlert,
    );
  }

  @override
  void dispose() {
    unawaited(phoneGps.stop());
    _alertTimer?.cancel();
    _subscription.cancel();
    _deviceChanges?.cancel();
    _statusTimer?.cancel();
    _gapTimer?.cancel();
    appearance.dispose();
    super.dispose();
  }
}
