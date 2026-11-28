// Main screen: waterfall, other station, messages as a chat, macro chips and
// the message box.

import 'dart:convert';

import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';
import 'package:share_plus/share_plus.dart';

import 'app_state.dart';
import 'macros_screen.dart';
import 'main.dart' show appVersion;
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
  bool _showWaterfall = true;

  AppState get state => widget.state;

  @override
  void initState() {
    super.initState();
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

  /// Bottom sheet to switch the radio service (or open the station settings).
  Future<void> _pickService() async {
    const what = {
      RadioService.ham: 'Call sign and grid square required.',
      RadioService.gmrs: 'Call sign required.',
      RadioService.frs:
          'Nothing required; without a call sign: $anonymousCall.',
    };
    final choice = await showModalBottomSheet<Object>(
      context: context,
      showDragHandle: true,
      builder: (context) => SafeArea(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            const Padding(
              padding: EdgeInsets.fromLTRB(16, 0, 16, 8),
              child: Align(
                alignment: Alignment.centerLeft,
                child: Text(
                  'Radio service',
                  style: TextStyle(fontWeight: FontWeight.bold),
                ),
              ),
            ),
            for (final r in RadioService.values)
              ListTile(
                leading: Icon(
                  r == state.settings.service
                      ? Icons.radio_button_checked
                      : Icons.radio_button_unchecked,
                ),
                title: Text(r.long),
                subtitle: Text(what[r]!),
                onTap: () => Navigator.pop(context, r),
              ),
            const Divider(height: 1),
            ListTile(
              leading: const Icon(Icons.settings),
              title: const Text('Station settings…'),
              onTap: () => Navigator.pop(context, 'settings'),
            ),
          ],
        ),
      ),
    );
    if (choice is RadioService) {
      await state.setService(choice);
    } else if (choice == 'settings') {
      await _openSettings();
    }
  }

  /// Bottom sheet listing the FRS or GMRS channels.
  Future<void> _pickChannel() async {
    final service = state.settings.service;
    String f(double mhz) => mhz.toStringAsFixed(4);
    String watts(double w) => w < 1 ? '0.5 W' : '${w.round()} W';
    final choice = await showModalBottomSheet<RadioChannel>(
      context: context,
      showDragHandle: true,
      isScrollControlled: true,
      builder: (context) => DraggableScrollableSheet(
        expand: false,
        initialChildSize: 0.6,
        maxChildSize: 0.9,
        builder: (context, scroll) => ListView(
          controller: scroll,
          children: [
            Padding(
              padding: const EdgeInsets.fromLTRB(16, 0, 16, 8),
              child: Text(
                '${service.short} channel',
                style: const TextStyle(fontWeight: FontWeight.bold),
              ),
            ),
            for (final c in state.channels)
              ListTile(
                leading: CircleAvatar(child: Text(c.name)),
                title: Text('${f(c.mhz)} MHz'),
                subtitle: Text(
                  c.repeater
                      ? 'Repeater: transmit ${f(c.txMhz)} MHz, up to ${watts(c.maxWatts)}'
                      : 'Up to ${watts(c.maxWatts)}',
                ),
                trailing: c.name == state.settings.channel
                    ? const Icon(Icons.check)
                    : null,
                onTap: () => Navigator.pop(context, c),
              ),
          ],
        ),
      ),
    );
    if (choice != null) await state.setChannel(choice);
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
                  state.setOtherCall(m.call);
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
        return Scaffold(
          appBar: AppBar(
            // Tapping the title picks the radio service.
            title: InkWell(
              onTap: _pickService,
              borderRadius: BorderRadius.circular(8),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('ChatterGram'),
                  Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      Flexible(
                        child: Text(
                          locked
                              ? '${state.settings.service.short} · transmit locked – set ${state.settings.stationMissing.join(' & ')}'
                              : _stationLine(state.settings),
                          overflow: TextOverflow.ellipsis,
                          style: Theme.of(context).textTheme.bodySmall
                              ?.copyWith(color: locked ? scheme.error : null),
                        ),
                      ),
                      Icon(
                        Icons.arrow_drop_down,
                        size: 18,
                        color: locked ? scheme.error : null,
                      ),
                    ],
                  ),
                ],
              ),
            ),
            actions: [
              _TxIndicator(state: state),
              IconButton(
                tooltip: _showWaterfall ? 'Hide waterfall' : 'Show waterfall',
                icon: Icon(_showWaterfall ? Icons.waves : Icons.waves_outlined),
                onPressed: () =>
                    setState(() => _showWaterfall = !_showWaterfall),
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
                    case 'clear':
                      _confirmClear();
                    case 'quit':
                      _quit();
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
                itemBuilder: (_) => const [
                  PopupMenuItem(value: 'settings', child: Text('Settings')),
                  PopupMenuItem(value: 'macros', child: Text('Edit macros')),
                  PopupMenuItem(value: 'ping', child: Text('Send ping')),
                  PopupMenuItem(
                    value: 'share',
                    child: Text('Share message log'),
                  ),
                  PopupMenuItem(value: 'clear', child: Text('Clear messages')),
                  PopupMenuItem(value: 'about', child: Text('About')),
                  PopupMenuDivider(),
                  PopupMenuItem(value: 'quit', child: Text('Quit')),
                ],
              ),
            ],
          ),
          body: SafeArea(
            child: Column(
              children: [
                AnimatedSize(
                  duration: const Duration(milliseconds: 200),
                  child: _showWaterfall
                      ? SizedBox(
                          height: 88,
                          child: Waterfall(engine: state.engine),
                        )
                      : const SizedBox(width: double.infinity),
                ),
                _OtherStationBar(
                  state: state,
                  onEdit: _editOtherCall,
                  onChannel: _pickChannel,
                ),
                Expanded(
                  child: _MessageList(
                    state: state,
                    onLongPress: _messageActions,
                  ),
                ),
                if (state.status.isNotEmpty)
                  Padding(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 12,
                      vertical: 2,
                    ),
                    child: Text(
                      state.status,
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: Theme.of(context).textTheme.bodySmall,
                    ),
                  ),
                _MacroBar(state: state, onRun: _runMacro, onEdit: _editMacros),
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

/// "N0CALL · FN31pr" for ham, "GMRS · WRXX123" or "FRS · ANONYMOUS" otherwise
/// (the grid square is ham only).
String _stationLine(Settings s) {
  if (s.service == RadioService.ham) return '${s.callSign} · ${s.grid}';
  return '${s.service.short} · ${s.txCallSign}';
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
    required this.onChannel,
  });

  final AppState state;
  final VoidCallback onEdit;
  final VoidCallback onChannel;

  @override
  Widget build(BuildContext context) {
    final has = state.otherCall.isNotEmpty;
    return Material(
      color: Theme.of(context).colorScheme.surfaceContainer,
      child: InkWell(
        onTap: onEdit,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
          child: Row(
            children: [
              const Icon(Icons.person_outline, size: 20),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  has
                      ? 'Working ${state.otherCall}'
                      // Short when the channel button shares the row.
                      : state.channels.isNotEmpty
                      ? 'No other station'
                      : 'No other station – tap a message or here',
                  style: TextStyle(fontWeight: has ? FontWeight.bold : null),
                ),
              ),
              if (has)
                IconButton(
                  visualDensity: VisualDensity.compact,
                  tooltip: 'Clear',
                  icon: const Icon(Icons.close, size: 18),
                  onPressed: () => state.setOtherCall(''),
                ),
              // FRS and GMRS: the channel the radio is on.
              if (state.channels.isNotEmpty)
                ActionChip(
                  visualDensity: VisualDensity.compact,
                  avatar: const Icon(Icons.radio, size: 16),
                  label: Text(
                    state.currentChannel == null
                        ? 'Channel ▾'
                        : 'Ch ${state.currentChannel!.name} ▾',
                  ),
                  tooltip: 'Choose the ${state.settings.service.short} channel',
                  onPressed: onChannel,
                ),
            ],
          ),
        ),
      ),
    );
  }
}

String _hms(DateTime t) =>
    '${t.hour.toString().padLeft(2, '0')}:${t.minute.toString().padLeft(2, '0')}:${t.second.toString().padLeft(2, '0')}';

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
                      style: text.bodyLarge?.copyWith(color: fg),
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
              textCapitalization: TextCapitalization.sentences,
              keyboardType: TextInputType.multiline,
              decoration: InputDecoration(
                hintText: locked
                    ? 'Set your call sign and grid to transmit'
                    : 'Message',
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
