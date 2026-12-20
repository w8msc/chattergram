// Main screen: waterfall, other station, messages as a chat, macro chips and
// the message box.

import 'dart:convert';

import 'package:material_ui/material_ui.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:share_plus/share_plus.dart';

import 'app_state.dart';
import 'fixed_width.dart';
import 'macros_screen.dart';
import 'notice_screen.dart';
import 'qso_sheet.dart';
import 'version.dart';
import 'native.dart';
import 'settings.dart';
import 'settings_screen.dart';
import 'waterfall.dart';

class ChatScreen extends StatefulWidget {
  const ChatScreen({super.key, required this.state});

  final AppState state;

  @override
  State<ChatScreen> createState() => _ChatScreenState();
}

class _ChatScreenState extends State<ChatScreen> {
  final _compose = TextEditingController();
  final _composeFocus = FocusNode();

  AppState get state => widget.state;

  @override
  void initState() {
    super.initState();
    _compose.text = state.demoDraft;
    _compose.addListener(() => setState(() {}));
    // First start: station details are needed before anything can be sent.
    if (!state.settings.stationComplete) {
      WidgetsBinding.instance.addPostFrameCallback(
        (_) => _openSettings(firstStart: true),
      );
    }
  }

  @override
  void dispose() {
    _compose.dispose();
    _composeFocus.dispose();
    super.dispose();
  }

  Future<void> _openSettings({bool firstStart = false}) async {
    await Navigator.of(context).push(
      MaterialPageRoute<void>(
        builder: (_) => SettingsScreen(state: state, firstStart: firstStart),
      ),
    );
  }

  void _send() {
    if (state.sendText(_compose.text)) _compose.clear();
  }

  void _runMacro(int i) {
    if (state.settings.macros[i].isEmpty) {
      _editMacros();
      return;
    }
    final text = state.runMacro(i, _compose.text);
    if (text != null) {
      _compose.value = TextEditingValue(
        text: text,
        selection: TextSelection.collapsed(offset: text.length),
      );
    }
  }

  Future<void> _editMacros([int? index]) async {
    await Navigator.of(context).push(
      MaterialPageRoute<void>(
        builder: (_) => MacrosScreen(state: state, editIndex: index),
      ),
    );
  }

  Future<void> _editOtherCall() async {
    final c = TextEditingController(text: state.otherCall);
    final result = await showDialog<String>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('Other station'),
        content: TextField(
          controller: c,
          autofocus: true,
          textCapitalization: TextCapitalization.characters,
          inputFormatters: callSignFormatters(),
          decoration: const InputDecoration(
            labelText: 'Call sign',
            helperText: 'Used for <CALL> in macros',
          ),
          onSubmitted: (v) => Navigator.pop(context, v),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context, ''),
            child: const Text('Clear'),
          ),
          TextButton(
            onPressed: () => Navigator.pop(context),
            child: const Text('Cancel'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(context, c.text),
            child: const Text('OK'),
          ),
        ],
      ),
    );
    if (result != null) state.setOtherCall(result);
  }

  Future<void> _shareLog() async {
    final f = await state.messageLogFile();
    if (!await f.exists()) {
      state.setStatus('The message log is empty');
      return;
    }
    await SharePlus.instance.share(
      ShareParams(
        files: [XFile(f.path, mimeType: 'text/plain')],
        subject: 'ChatterGram message log',
      ),
    );
  }

  Future<void> _shareRecordings() async {
    final files = await state.recordings();
    if (files.isEmpty) {
      state.setStatus(
        state.settings.debugMode
            ? 'No receptions recorded yet'
            : 'Recordings are made in debugging mode (Settings)',
      );
      return;
    }
    // The newest 50: a share with hundreds of files may not go through.
    await SharePlus.instance.share(
      ShareParams(
        files: [
          for (final f in files.take(50)) XFile(f.path, mimeType: 'audio/wav'),
        ],
        subject: 'ChatterGram recordings',
      ),
    );
  }

  Future<void> _logQso() async {
    await showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (_) => QsoSheet(state: state),
    );
  }

  Future<void> _shareAdif() async {
    final f = await state.adifFile();
    if (!await f.exists()) {
      state.setStatus('The ADIF log is empty: log a QSO first');
      return;
    }
    await SharePlus.instance.share(
      ShareParams(
        files: [XFile(f.path, mimeType: 'text/plain')],
        subject: 'ChatterGram ADIF log',
      ),
    );
  }

  /// Bottom sheet with the ham band plan: bands, their FM and USB presets,
  /// another frequency, or no band.
  Future<void> _pickBand() async {
    var band =
        state.settings.band.isNotEmpty &&
            state.bands.contains(state.settings.band)
        ? state.settings.band
        : (state.bands.contains('2m') ? '2m' : state.bands.first);
    await showModalBottomSheet<void>(
      context: context,
      showDragHandle: true,
      isScrollControlled: true,
      builder: (sheet) => StatefulBuilder(
        builder: (sheet, setSheet) {
          final presets = state.presets.where((p) => p.band == band).toList();
          final s = state.settings;
          Future<void> choose(String b, double mhz, [String? mode]) async {
            Navigator.pop(sheet);
            await state.setBandAndFrequency(b, mhz, mode: mode);
          }

          return DraggableScrollableSheet(
            expand: false,
            initialChildSize: 0.6,
            maxChildSize: 0.9,
            builder: (sheet, scroll) => ListView(
              controller: scroll,
              children: [
                Padding(
                  padding: const EdgeInsets.fromLTRB(16, 0, 16, 8),
                  child: Text(
                    'Band (${s.iaruPlan ? 'IARU Region 1' : 'US (ARRL)'} band plan)',
                    style: const TextStyle(fontWeight: FontWeight.bold),
                  ),
                ),
                Padding(
                  padding: const EdgeInsets.symmetric(horizontal: 12),
                  child: Wrap(
                    spacing: 6,
                    children: [
                      for (final b in state.bands)
                        ChoiceChip(
                          label: Text(b),
                          selected: b == band,
                          onSelected: (_) => setSheet(() => band = b),
                        ),
                    ],
                  ),
                ),
                for (final p in presets)
                  ListTile(
                    leading: Icon(
                      p.usb ? Icons.graphic_eq : Icons.settings_input_antenna,
                    ),
                    title: Text('${p.mhz.toStringAsFixed(3)} MHz ${p.mode}'),
                    subtitle: Text(p.usb ? 'USB dial frequency' : 'FM channel'),
                    trailing:
                        s.band == p.band && (s.freqMhz - p.mhz).abs() < 1e-6
                        ? const Icon(Icons.check)
                        : null,
                    onTap: () => choose(p.band, p.mhz, p.mode),
                  ),
                const Divider(height: 1),
                ListTile(
                  leading: const Icon(Icons.edit),
                  title: const Text('Other frequency…'),
                  onTap: () async {
                    final mhz = await _askFrequency();
                    if (mhz == null || !sheet.mounted) return;
                    await choose(state.engine.adifBand(mhz), mhz);
                  },
                ),
                ListTile(
                  leading: const Icon(Icons.block),
                  title: const Text('No band'),
                  subtitle: const Text('BAND and FREQ are left out of the log'),
                  onTap: () => choose('', 0),
                ),
                const Padding(
                  padding: EdgeInsets.all(16),
                  child: Text(
                    'Presets sit in data and digital segments of the band plan, clear of calling '
                    'frequencies, APRS and beacons. Local band plans take precedence.',
                  ),
                ),
              ],
            ),
          );
        },
      ),
    );
  }

  Future<double?> _askFrequency() async {
    final c = TextEditingController(
      text: state.settings.freqMhz > 0 ? formatMhz(state.settings.freqMhz) : '',
    );
    final result = await showDialog<double>(
      context: context,
      builder: (dialog) => AlertDialog(
        title: const Text('Frequency'),
        content: TextField(
          controller: c,
          autofocus: true,
          keyboardType: const TextInputType.numberWithOptions(decimal: true),
          inputFormatters: [
            FilteringTextInputFormatter.allow(RegExp('[0-9.]')),
          ],
          decoration: const InputDecoration(
            suffixText: 'MHz',
            hintText: 'e.g. 145.530',
          ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(dialog),
            child: const Text('Cancel'),
          ),
          FilledButton(
            onPressed: () {
              final v = double.tryParse(c.text);
              Navigator.pop(
                dialog,
                v != null && v > 0 && v < 300000 ? v : null,
              );
            },
            child: const Text('OK'),
          ),
        ],
      ),
    );
    c.dispose();
    return result;
  }

  /// Stops transmitting, releases the microphone and closes the app.
  Future<void> _quit() async {
    if (state.busy || state.queued > 0) {
      final ok = await showDialog<bool>(
        context: context,
        builder: (context) => AlertDialog(
          title: const Text('Quit while transmitting?'),
          content: const Text(
            'The transmission stops and queued messages are dropped.',
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.pop(context, false),
              child: const Text('Cancel'),
            ),
            FilledButton(
              onPressed: () => Navigator.pop(context, true),
              child: const Text('Quit'),
            ),
          ],
        ),
      );
      if (ok != true) return;
    }
    state.stopAll();
    state.engine.stop();
    await SystemNavigator.pop();
  }

  Future<void> _confirmClear() async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('Clear messages?'),
        content: const Text(
          'Removes them from the screen. The message log file is kept.',
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context, false),
            child: const Text('Cancel'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(context, true),
            child: const Text('Clear'),
          ),
        ],
      ),
    );
    if (ok == true) state.clearMessages();
  }

  void _messageActions(ChatMessage m) {
    showModalBottomSheet<void>(
      context: context,
      builder: (context) => SafeArea(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            if (m.call.isNotEmpty && m.kind != MessageKind.sent)
              ListTile(
                leading: const Icon(Icons.person),
                title: Text('Make ${m.call} the other station'),
                onTap: () {
                  state.selectCaller(m.call);
                  Navigator.pop(context);
                },
              ),
            if (m.text.isNotEmpty) ...[
              ListTile(
                leading: const Icon(Icons.copy),
                title: const Text('Copy text'),
                onTap: () {
                  Clipboard.setData(ClipboardData(text: m.text));
                  Navigator.pop(context);
                },
              ),
              ListTile(
                leading: const Icon(Icons.edit),
                title: const Text('Copy to message box'),
                onTap: () {
                  _compose.text += m.text;
                  Navigator.pop(context);
                },
              ),
            ],
          ],
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: state,
      builder: (context, _) {
        final scheme = Theme.of(context).colorScheme;
        final locked = !state.settings.stationComplete;
        // On its side the phone has little height: the status goes to the top
        // bar and Clear to the macro row, instead of a line of their own.
        final landscape =
            MediaQuery.orientationOf(context) == Orientation.landscape;
        final station = locked
            ? 'Transmit locked – tap to set ${state.settings.stationMissing.join(' & ')}'
            : '${state.settings.callSign} · ${state.settings.grid}';
        final onClear = state.messages.isEmpty ? null : _confirmClear;
        return Scaffold(
          appBar: AppBar(
            // Tapping the title opens the station settings. On its side the
            // other station, band and QSO log share the top bar with it.
            title: _withOtherStation(
              landscape,
              InkWell(
                onTap: _openSettings,
                borderRadius: BorderRadius.circular(8),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Text('ChatterGram'),
                    Text(
                      landscape && state.status.isNotEmpty
                          ? '$station · ${state.status}'
                          : station,
                      overflow: TextOverflow.ellipsis,
                      style: Theme.of(context).textTheme.bodySmall
                          ?.copyWith(color: locked ? scheme.error : null),
                    ),
                  ],
                ),
              ),
              _OtherStationBar(
                state: state,
                inTopBar: true,
                onEdit: _editOtherCall,
                onBand: _pickBand,
                onLog: _logQso,
              ),
            ),
            actions: [
              _TxIndicator(state: state),
              IconButton(
                tooltip: state.settings.showWaterfall
                    ? 'Hide waterfall'
                    : 'Show waterfall',
                isSelected: state.settings.showWaterfall,
                icon: const Icon(Icons.waves),
                onPressed: () => setState(() {
                  state.settings.setShowWaterfall(
                    !state.settings.showWaterfall,
                  );
                }),
              ),
              PopupMenuButton<String>(
                onSelected: (v) {
                  switch (v) {
                    case 'settings':
                      _openSettings();
                    case 'macros':
                      _editMacros();
                    case 'ping':
                      state.sendPing();
                    case 'share':
                      _shareLog();
                    case 'adif':
                      _shareAdif();
                    case 'recordings':
                      _shareRecordings();
                    case 'quit':
                      _quit();
                    case 'notice':
                      showNotice(context, state.engine.operatorNotice);
                    case 'about':
                      showAboutDialog(
                        context: context,
                        applicationName: 'ChatterGram',
                        applicationVersion: appVersion,
                        applicationLegalese:
                            'Copyright © 2026 Mike Case. MIT License.\n\n'
                            'Uses the COFDM modem of Rattlegram by Ahmet Inan (0BSD) and works over the air with '
                            'Rattlegram; audio by miniaudio. Audio is processed on this phone and never leaves it.',
                      );
                  }
                },
                itemBuilder: (_) => [
                  const PopupMenuItem(
                    value: 'settings',
                    child: Text('Settings'),
                  ),
                  const PopupMenuItem(
                    value: 'macros',
                    child: Text('Edit macros'),
                  ),
                  const PopupMenuItem(value: 'ping', child: Text('Send ping')),
                  const PopupMenuItem(
                    value: 'share',
                    child: Text('Share message log'),
                  ),
                  const PopupMenuItem(
                    value: 'adif',
                    child: Text('Share ADIF log'),
                  ),
                  const PopupMenuItem(
                    value: 'recordings',
                    child: Text('Share recordings'),
                  ),
                  const PopupMenuItem(
                    value: 'notice',
                    child: Text('Operator responsibility'),
                  ),
                  const PopupMenuItem(value: 'about', child: Text('About')),
                  // iOS apps don't offer Quit (the app switcher closes them).
                  if (defaultTargetPlatform != TargetPlatform.iOS) ...[
                    const PopupMenuDivider(),
                    const PopupMenuItem(value: 'quit', child: Text('Quit')),
                  ],
                ],
              ),
            ],
          ),
          body: SafeArea(
            child: Column(
              children: [
                // Shown or hidden with the button in the top bar.
                if (state.settings.showWaterfall)
                  SizedBox(height: 88, child: Waterfall(engine: state.engine)),
                if (!landscape)
                  _OtherStationBar(
                    state: state,
                    onEdit: _editOtherCall,
                    onBand: _pickBand,
                    onLog: _logQso,
                  ),
                Expanded(
                  child: _MessageList(
                    state: state,
                    onLongPress: _messageActions,
                  ),
                ),
                // Status on the left, Clear on the right, between the messages
                // and the macros (like the desktop's Clear Messages).
                if (!landscape)
                  Padding(
                    padding: const EdgeInsets.only(left: 12, right: 4),
                    child: Row(
                      children: [
                        Expanded(
                          child: Text(
                            state.status,
                            maxLines: 1,
                            overflow: TextOverflow.ellipsis,
                            style: Theme.of(context).textTheme.bodySmall,
                          ),
                        ),
                        TextButton.icon(
                          style: TextButton.styleFrom(
                            visualDensity: VisualDensity.compact,
                          ),
                          icon: const Icon(
                            Icons.delete_sweep_outlined,
                            size: 18,
                          ),
                          label: const Text('Clear'),
                          onPressed: onClear,
                        ),
                      ],
                    ),
                  ),
                Row(
                  children: [
                    Expanded(
                      child: _MacroBar(
                        state: state,
                        onRun: _runMacro,
                        onEdit: _editMacros,
                      ),
                    ),
                    if (landscape)
                      IconButton(
                        tooltip: 'Clear messages',
                        icon: const Icon(Icons.delete_sweep_outlined),
                        onPressed: onClear,
                      ),
                  ],
                ),
                _ComposeBar(
                  state: state,
                  controller: _compose,
                  focus: _composeFocus,
                  locked: locked,
                  onSend: _send,
                  onLocked: _openSettings,
                ),
              ],
            ),
          ),
        );
      },
    );
  }
}

/// [title], with [station] beside it when [beside] (landscape).
Widget _withOtherStation(bool beside, Widget title, Widget station) {
  if (!beside) return title;
  return Row(
    children: [
      Flexible(flex: 2, child: title),
      const SizedBox(width: 16),
      Expanded(flex: 3, child: station),
    ],
  );
}

/// "2m · 145.530 ▾", "2m ▾" or "Band ▾".
String _bandLabel(AppState state) {
  final s = state.settings;
  if (s.band.isEmpty && s.freqMhz <= 0) return 'Band ▾';
  final f = s.freqMhz > 0 ? formatMhz(s.freqMhz) : '';
  return '${[s.band, f].where((x) => x.isNotEmpty).join(' · ')} ▾';
}

class _TxIndicator extends StatelessWidget {
  const _TxIndicator({required this.state});

  final AppState state;

  @override
  Widget build(BuildContext context) {
    final tx = state.busy;
    var label = tx ? 'TX' : 'RX';
    if (state.queued > 0) label += ' +${state.queued}';
    // Only shows the state; a long press explains it.
    var tip = state.transmitting
        ? 'TX: transmitting now. Receiving is paused until it ends.'
        : tx
        ? 'TX: pausing between queued messages.'
        : 'RX: listening and decoding messages from the microphone.';
    if (state.queued > 0) tip += ' ${state.queued} waiting to be sent.';
    if (tx || state.queued > 0) {
      tip += ' The stop button ends it and drops the queue.';
    }
    return Tooltip(
      message: tip,
      triggerMode: TooltipTriggerMode.tap,
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 4),
        child: Container(
          padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
          decoration: BoxDecoration(
            color: tx ? const Color(0xFFC62828) : const Color(0xFF2E7D32),
            borderRadius: BorderRadius.circular(6),
          ),
          child: Text(
            label,
            style: const TextStyle(
              color: Colors.white,
              fontWeight: FontWeight.bold,
            ),
          ),
        ),
      ),
    );
  }
}

class _OtherStationBar extends StatelessWidget {
  const _OtherStationBar({
    required this.state,
    required this.onEdit,
    required this.onBand,
    required this.onLog,
    this.inTopBar = false,
  });

  final AppState state;
  final bool inTopBar;
  final VoidCallback onEdit;
  final VoidCallback onBand;
  final VoidCallback onLog;

  @override
  Widget build(BuildContext context) {
    final has = state.otherCall.isNotEmpty;
    // In the top bar: a rounded box in the body text size (the title's
    // larger text style would otherwise apply).
    final shape = inTopBar
        ? RoundedRectangleBorder(borderRadius: BorderRadius.circular(20))
        : null;
    final textStyle = inTopBar
        ? Theme.of(context).textTheme.bodyMedium
        : const TextStyle();
    return Material(
      color: Theme.of(context).colorScheme.surfaceContainer,
      shape: shape,
      clipBehavior: inTopBar ? Clip.antiAlias : Clip.none,
      child: InkWell(
        onTap: onEdit,
        child: Padding(
          padding: inTopBar
              ? const EdgeInsets.symmetric(horizontal: 8)
              : const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
          child: Row(
            children: [
              const Icon(Icons.person_outline, size: 20),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  has
                      ? 'Working ${state.otherCall}'
                      // Short: the band and Log buttons share the row.
                      : 'No other station',
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: textStyle?.copyWith(
                    fontWeight: has ? FontWeight.bold : null,
                  ),
                ),
              ),
              if (has)
                IconButton(
                  visualDensity: VisualDensity.compact,
                  tooltip: 'Clear other station',
                  icon: const Icon(Icons.close, size: 18),
                  onPressed: () => state.setOtherCall(''),
                ),
              // Band and frequency, and the QSO log.
              ActionChip(
                visualDensity: VisualDensity.compact,
                avatar: const Icon(Icons.radio, size: 16),
                label: Text(_bandLabel(state)),
                tooltip: 'Band and frequency (BAND and FREQ in the log)',
                onPressed: onBand,
              ),
              IconButton(
                visualDensity: VisualDensity.compact,
                tooltip: state.qsoStart == null
                    ? 'Log QSO'
                    : 'Log QSO (since ${state.qsoStart!.toIso8601String().substring(11, 16)} UTC)',
                icon: Badge(
                  isLabelVisible: state.qsoStart != null,
                  smallSize: 8,
                  child: const Icon(Icons.edit_note),
                ),
                onPressed: onLog,
              ),
            ],
          ),
        ),
      ),
    );
  }
}

/// Message times, like every time in the app, are UTC.
String _hms(DateTime time) {
  final t = time.toUtc();
  return '${t.hour.toString().padLeft(2, '0')}:${t.minute.toString().padLeft(2, '0')}:${t.second.toString().padLeft(2, '0')}Z';
}

class _MessageList extends StatelessWidget {
  const _MessageList({required this.state, required this.onLongPress});

  final AppState state;
  final void Function(ChatMessage) onLongPress;

  @override
  Widget build(BuildContext context) {
    final messages = state.messages;
    if (messages.isEmpty) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Text(
            'Messages you send and receive appear here. Tap a call sign to work that station; long-press a message for more.',
            textAlign: TextAlign.center,
            style: TextStyle(
              color: Theme.of(context).colorScheme.onSurfaceVariant,
            ),
          ),
        ),
      );
    }
    // Newest at the bottom; reversed so the list starts there.
    return ListView.builder(
      reverse: true,
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 8),
      itemCount: messages.length,
      itemBuilder: (context, i) {
        final m = messages[messages.length - 1 - i];
        return _Bubble(
          message: m,
          isOther: m.call.isNotEmpty && m.call == state.otherCall,
          onTap: m.kind != MessageKind.sent && m.call.isNotEmpty
              ? () => state.setOtherCall(m.call)
              : null,
          onLongPress: () => onLongPress(m),
        );
      },
    );
  }
}

class _Bubble extends StatelessWidget {
  const _Bubble({
    required this.message,
    required this.isOther,
    this.onTap,
    required this.onLongPress,
  });

  final ChatMessage message;
  final bool isOther;
  final VoidCallback? onTap;
  final VoidCallback onLongPress;

  @override
  Widget build(BuildContext context) {
    final scheme = Theme.of(context).colorScheme;
    final text = Theme.of(context).textTheme;
    final m = message;
    if (m.kind == MessageKind.info) {
      return GestureDetector(
        onTap: onTap,
        onLongPress: onLongPress,
        child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 4),
          child: Center(
            child: Text(
              '${_hms(m.time)}  ${m.call.isEmpty ? '' : '${m.call} · '}${m.info}',
              style: text.bodySmall?.copyWith(color: scheme.onSurfaceVariant),
            ),
          ),
        ),
      );
    }
    final sent = m.kind == MessageKind.sent;
    final bg = sent ? scheme.primaryContainer : scheme.surfaceContainerHighest;
    final fg = sent ? scheme.onPrimaryContainer : scheme.onSurface;
    return Align(
      alignment: sent ? Alignment.centerRight : Alignment.centerLeft,
      child: ConstrainedBox(
        constraints: BoxConstraints(
          maxWidth: MediaQuery.sizeOf(context).width * 0.82,
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 3),
          child: Material(
            color: bg,
            borderRadius: BorderRadius.only(
              topLeft: const Radius.circular(16),
              topRight: const Radius.circular(16),
              bottomLeft: Radius.circular(sent ? 16 : 4),
              bottomRight: Radius.circular(sent ? 4 : 16),
            ),
            child: InkWell(
              borderRadius: BorderRadius.circular(16),
              onTap: onTap,
              onLongPress: onLongPress,
              child: Padding(
                padding: const EdgeInsets.fromLTRB(12, 6, 12, 8),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Text.rich(
                      TextSpan(
                        children: [
                          TextSpan(
                            text: m.call,
                            style: TextStyle(
                              fontWeight: FontWeight.bold,
                              color: isOther && !sent ? scheme.primary : fg,
                            ),
                          ),
                          TextSpan(
                            text:
                                '  ${_hms(m.time)}${m.info.startsWith('Transmitted (') ? '  ${m.info.substring(12)}' : ''}',
                          ),
                        ],
                      ),
                      style: text.labelSmall?.copyWith(
                        color: fg.withValues(alpha: 0.75),
                      ),
                    ),
                    const SizedBox(height: 2),
                    Text(
                      m.text.isEmpty ? m.info : m.text,
                      style: fixedWidth(text.bodyLarge?.copyWith(color: fg)),
                    ),
                  ],
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _MacroBar extends StatelessWidget {
  const _MacroBar({
    required this.state,
    required this.onRun,
    required this.onEdit,
  });

  final AppState state;
  final void Function(int) onRun;
  final void Function([int?]) onEdit;

  @override
  Widget build(BuildContext context) {
    final macros = state.settings.macros;
    return SizedBox(
      height: 48,
      child: ListView(
        scrollDirection: Axis.horizontal,
        padding: const EdgeInsets.symmetric(horizontal: 8),
        children: [
          for (var i = 0; i < macros.length; ++i)
            if (!macros[i].isEmpty)
              Padding(
                padding: const EdgeInsets.only(right: 6),
                child: GestureDetector(
                  onLongPress: () => onEdit(i),
                  child: ActionChip(
                    label: Text(
                      macros[i].label.isEmpty
                          ? macros[i].text.trim().characters.take(10).toString()
                          : macros[i].label,
                    ),
                    onPressed: () => onRun(i),
                  ),
                ),
              ),
          ActionChip(
            avatar: const Icon(Icons.edit, size: 16),
            label: const Text('Macros'),
            onPressed: () => onEdit(),
          ),
        ],
      ),
    );
  }
}

class _ComposeBar extends StatelessWidget {
  const _ComposeBar({
    required this.state,
    required this.controller,
    required this.focus,
    required this.locked,
    required this.onSend,
    required this.onLocked,
  });

  final AppState state;
  final TextEditingController controller;
  final FocusNode focus;
  final bool locked;
  final VoidCallback onSend;
  final VoidCallback onLocked;

  @override
  Widget build(BuildContext context) {
    final scheme = Theme.of(context).colorScheme;
    final bytes = utf8.encode(controller.text).length;
    final parts = bytes == 0 ? 0 : state.engine.split(controller.text).length;
    String? counter;
    if (bytes > 0) {
      counter = parts > 1
          ? '$bytes bytes · $parts messages'
          : '$bytes/$payloadMax';
    }
    return Padding(
      padding: const EdgeInsets.fromLTRB(8, 4, 8, 8),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.end,
        children: [
          Expanded(
            child: TextField(
              controller: controller,
              focusNode: focus,
              minLines: 1,
              maxLines: 5,
              style: fixedWidth(Theme.of(context).textTheme.bodyLarge),
              textCapitalization: TextCapitalization.sentences,
              keyboardType: TextInputType.multiline,
              decoration: InputDecoration(
                hintText: locked ? 'Set your call sign to transmit' : 'Message',
                helperText: counter,
                helperStyle: TextStyle(
                  color: parts > 1 ? scheme.tertiary : null,
                ),
                border: OutlineInputBorder(
                  borderRadius: BorderRadius.circular(24),
                ),
                contentPadding: const EdgeInsets.symmetric(
                  horizontal: 16,
                  vertical: 10,
                ),
                isDense: true,
              ),
            ),
          ),
          const SizedBox(width: 8),
          Padding(
            padding: EdgeInsets.only(bottom: counter == null ? 0 : 22),
            child: state.busy
                ? IconButton.filled(
                    tooltip: 'Stop and drop the queue',
                    style: IconButton.styleFrom(
                      backgroundColor: const Color(0xFFC62828),
                      foregroundColor: Colors.white,
                    ),
                    icon: const Icon(Icons.stop),
                    onPressed: state.stopAll,
                  )
                : locked
                ? IconButton.filledTonal(
                    tooltip: 'Transmit locked',
                    icon: const Icon(Icons.lock),
                    onPressed: onLocked,
                  )
                : IconButton.filled(
                    tooltip: 'Transmit',
                    icon: const Icon(Icons.send),
                    onPressed: controller.text.trim().isEmpty ? null : onSend,
                  ),
          ),
        ],
      ),
    );
  }
}
