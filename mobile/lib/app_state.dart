// Everything behind the screens: messages, the send queue, the message log
// and the transmit lock. Mirrors the desktop main window's logic.

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:path_provider/path_provider.dart';

import 'macros.dart';
import 'native.dart';
import 'settings.dart';

enum MessageKind { received, sent, info }

class ChatMessage {
  ChatMessage(this.kind, this.call, this.info, [this.text = ''])
    : time = DateTime.now();

  final MessageKind kind;
  final String call;
  final String info; // "Received", "Transmitted (1/2)", "Got ping", ...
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
  var line = '$stamp  ${m.call.isEmpty ? '-' : m.call}  ${m.info}';
  if (m.text.isNotEmpty) {
    line +=
        ': ${m.text.replaceAll('\r\n', '\n').replaceAll('\r', '\n').replaceAll('\n', '\n    ')}';
  }
  return '$line\n';
}

class AppState extends ChangeNotifier {
  AppState(this.settings, this.engine) {
    _subscription = engine.events.listen(_onEvent);
    // Drop a stored channel the service doesn't have.
    for (final r in [RadioService.gmrs, RadioService.frs]) {
      final names = channelsFor(r).map((c) => c.name);
      if (!names.contains(settings.channels[r])) settings.channels[r] = '';
    }
  }

  /// The FRS or GMRS channel list; empty for ham, which uses bands.
  List<RadioChannel> channelsFor(RadioService r) => r == RadioService.ham
      ? const []
      : engine.channels(gmrs: r == RadioService.gmrs);

  List<RadioChannel> get channels => channelsFor(settings.service);

  /// The selected channel of the current service, or null.
  RadioChannel? get currentChannel {
    for (final c in channels) {
      if (c.name == settings.channel) return c;
    }
    return null;
  }

  Future<void> setChannel(RadioChannel c) async {
    settings.channel = c.name;
    await settings.save();
    final service = settings.service.short;
    String f(double mhz) => mhz.toStringAsFixed(4);
    setStatus(
      c.repeater
          ? 'Set your radio to $service repeater channel ${c.name}: receive ${f(c.mhz)}, transmit ${f(c.txMhz)} MHz'
          : 'Set your radio to $service channel ${c.name} (${f(c.mhz)} MHz)',
    );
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

  /// Switches the radio service; its own call sign and macros take effect.
  Future<void> setService(RadioService service) async {
    if (service == settings.service) return;
    settings.service = service;
    await settings.save();
    setStatus(
      settings.stationComplete
          ? 'Radio service: ${service.long}'
          : 'Transmit locked: ${service.long} needs your ${settings.stationMissing.join(' and ')}',
    );
  }

  Future<void> saveSettings() async {
    await settings.save();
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
      _queue.add(_Outgoing(parts[i], settings.txCallSign, info));
    }
    _kick();
    return true;
  }

  void sendPing() {
    if (!_canTransmit()) return;
    _queue.add(_Outgoing(const [], settings.txCallSign, 'Sent ping'));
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
        myCall: settings.txCallSign,
        myGrid: settings.stationGrid, // ham only
        theirCall: otherCall,
        lastMessage: lastMessage,
      ),
    );
    if (r.missing.isNotEmpty) {
      setStatus('Nothing to insert for ${r.missing.join(', ')}');
    }
    var text = (r.clear ? '' : current) + r.text;
    if (r.ping) sendPing();
    if (r.transmit && sendText(text)) text = '';
    return text;
  }

  /// Sample station and conversation for screenshots; only used in builds
  /// made with --dart-define=CHATTERGRAM_DEMO=true. Nothing is saved.
  void loadDemo() {
    settings
      ..callSign = 'N0CALL'
      ..grid = 'FN31pr';
    otherCall = 'DL1ABC';
    lastMessage = 'N0CALL de DL1ABC: copied you fine at 14:02Z, grid JO62. Name is Ahmet, rig is a handheld and a laptop.';
    messages.addAll([
      ChatMessage(
        MessageKind.sent,
        'N0CALL',
        'Transmitted',
        'CQ CQ CQ de N0CALL N0CALL pse k',
      ),
      ChatMessage(MessageKind.info, 'DL1ABC', 'Got ping'),
      ChatMessage(
        MessageKind.received,
        'DL1ABC',
        'Received',
        'N0CALL de DL1ABC',
      ),
      ChatMessage(
        MessageKind.sent,
        'N0CALL',
        'Transmitted',
        'DL1ABC de N0CALL: copied you fine at 14:01Z, grid FN31. ',
      ),
      ChatMessage(MessageKind.received, 'DL1ABC', 'Received', lastMessage),
      ChatMessage(MessageKind.received, 'G4XYZ', 'Received', 'QRZ? de G4XYZ k'),
    ]);
    notifyListeners();
  }

  void clearMessages() {
    messages.clear();
    notifyListeners();
  }

  void _onEvent(EngineEvent e) {
    String from() =>
        'From ${e.callSign} · mode ${e.mode} · CFO ${e.cfo.toStringAsFixed(1)} Hz';
    void heard() {
      if (otherCall.isEmpty && e.callSign != settings.txCallSign) {
        otherCall = e.callSign;
      }
    }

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
      case EngineEventType.sync:
        setStatus(from());
      case EngineEventType.unsupported:
        setStatus(from());
        _log(MessageKind.info, e.callSign, 'Mode ${e.mode} unsupported');
      case EngineEventType.ping:
        setStatus(from());
        heard();
        _log(MessageKind.info, e.callSign, 'Got ping');
      case EngineEventType.heapError:
        setStatus('Not enough memory');
      case EngineEventType.decodeFailed:
        _log(MessageKind.info, e.callSign, 'Decoding failed');
      case EngineEventType.received:
        setStatus(
          e.flippedBits == 1
              ? '1 bit flip corrected'
              : '${e.flippedBits} bit flips corrected',
        );
        final text = e.text.trim();
        lastMessage = text;
        heard();
        _log(MessageKind.received, e.callSign, 'Received', text);
    }
  }

  @override
  void dispose() {
    _subscription.cancel();
    _statusTimer?.cancel();
    _gapTimer?.cancel();
    super.dispose();
  }
}
