// Settings: station (required before transmitting), audio devices,
// transmitter and appearance.

import 'dart:async';

import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';

import 'app_state.dart';
import 'audio_devices.dart';
import 'native.dart';
import 'settings.dart';

class SettingsScreen extends StatefulWidget {
  const SettingsScreen({
    super.key,
    required this.state,
    this.firstStart = false,
  });

  final AppState state;
  final bool firstStart;

  @override
  State<SettingsScreen> createState() => _SettingsScreenState();
}

class _SettingsScreenState extends State<SettingsScreen> {
  late final _call = TextEditingController(
    text: widget.state.settings.callSign,
  );
  late final _grid = TextEditingController(text: widget.state.settings.grid);
  late bool _iaru = widget.state.settings.iaruPlan;
  late int _carrier = widget.state.settings.carrier;
  late int _noise = widget.state.settings.noiseSymbols;
  late bool _fancy = widget.state.settings.fancyHeader;
  late Appearance _appearance = widget.state.settings.appearance;
  late String _input = widget.state.settings.inputDevice;
  late String _output = widget.state.settings.outputDevice;
  late bool _callAlert = widget.state.settings.callAlert;
  late bool _debugMode = widget.state.settings.debugMode;
  late RecordingMode _recordMode = widget.state.settings.recordMode;
  late int _maxRecordings = widget.state.settings.maxRecordings;
  late int _maxMegabytes = widget.state.settings.maxMegabytes;

  bool get _recording => _debugMode && _recordMode != RecordingMode.off;

  /// The offered limits, with the saved one if it is not among them.
  static List<int> _choices(List<int> offered, int current) =>
      ({...offered, current}.toList()..sort());
  List<AudioDeviceInfo> _devices = const [];
  StreamSubscription<void>? _deviceChanges;

  @override
  void initState() {
    super.initState();
    _call.addListener(() => setState(() {}));
    _grid.addListener(() => setState(() {}));
    _loadDevices();
    _deviceChanges = widget.state.audioDevices.changes.listen(
      (_) => _loadDevices(),
    );
  }

  Future<void> _loadDevices() async {
    final d = await widget.state.audioDevices.list();
    if (mounted) setState(() => _devices = d);
  }

  /// Choices for one direction: the phone's choice, the connected devices,
  /// and the saved device if it is not connected now.
  List<DropdownMenuItem<String>> _deviceItems(bool input, String selected) {
    final connected = [
      for (final d in _devices)
        if (d.input == input) d,
    ];
    return [
      const DropdownMenuItem(value: '', child: Text('Automatic')),
      for (final d in connected)
        DropdownMenuItem(value: d.key, child: Text(d.label)),
      if (selected.isNotEmpty && !connected.any((d) => d.key == selected))
        DropdownMenuItem(
          value: selected,
          child: Text('${labelOfKey(selected)} (not connected)'),
        ),
    ];
  }

  @override
  void dispose() {
    _deviceChanges?.cancel();
    _call.dispose();
    _grid.dispose();
    super.dispose();
  }

  String get _callText => _call.text.trim().toUpperCase();

  bool get _callOk => validCallSign(_callText);

  bool get _gridOk => validStationGrid(_grid.text);

  // Empty fields may be saved (transmit stays locked), half-typed ones not.
  bool get _canSave =>
      (_callText.isEmpty || _callOk) && (_grid.text.isEmpty || _gridOk);

  Future<void> _save() async {
    final s = widget.state.settings
      ..iaruPlan = _iaru
      ..callSign = _callText
      ..grid = normalizeGrid(_grid.text)
      ..carrier = _carrier
      ..noiseSymbols = _noise
      ..fancyHeader = _fancy
      ..appearance = _appearance
      ..inputDevice = _input
      ..outputDevice = _output
      ..callAlert = _callAlert
      ..debugMode = _debugMode
      ..recordMode = _recordMode
      ..maxRecordings = _maxRecordings
      ..maxMegabytes = _maxMegabytes;
    await widget.state.saveSettings();
    if (!mounted) return;
    Navigator.pop(context);
    if (s.stationComplete && widget.firstStart) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(content: Text('Saved. Transmitting is unlocked.')),
      );
    }
  }

  @override
  Widget build(BuildContext context) {
    final scheme = Theme.of(context).colorScheme;
    final complete = _callOk && (_grid.text.isEmpty || _gridOk);
    return Scaffold(
      appBar: AppBar(
        title: const Text('Settings'),
        actions: [
          TextButton(
            onPressed: _canSave ? _save : null,
            child: const Text('Save'),
          ),
        ],
      ),
      body: SafeArea(
        child: ListView(
          padding: const EdgeInsets.all(16),
          children: [
            Text('Station', style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 8),
            Card(
              color: complete
                  ? scheme.secondaryContainer
                  : scheme.errorContainer,
              child: Padding(
                padding: const EdgeInsets.all(12),
                child: Row(
                  children: [
                    Icon(
                      complete ? Icons.lock_open : Icons.lock,
                      color: complete
                          ? scheme.onSecondaryContainer
                          : scheme.onErrorContainer,
                    ),
                    const SizedBox(width: 12),
                    Expanded(
                      child: Text(
                        complete
                            ? 'Transmitting is unlocked.'
                            : 'Your call sign is required before ChatterGram will transmit; the grid square is optional. '
                                  'They are saved on this phone and only need to be entered once.',
                        style: TextStyle(
                          color: complete
                              ? scheme.onSecondaryContainer
                              : scheme.onErrorContainer,
                        ),
                      ),
                    ),
                  ],
                ),
              ),
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _call,
              autofocus: widget.firstStart && _call.text.isEmpty,
              textCapitalization: TextCapitalization.characters,
              inputFormatters: callSignFormatters(),
              decoration: InputDecoration(
                labelText: 'Call sign',
                hintText: 'required, e.g. W1AW, W1AW/P or VE3/W1AW',
                border: const OutlineInputBorder(),
                errorText: _callText.isNotEmpty && !_callOk
                    ? 'Letters and digits, up to 9 (W1AW/P: up to 15)'
                    : null,
                // The header has no room for a slash: say what goes on air.
                helperText: _callOk && _callText.contains('/')
                    ? 'Transmissions identify you as '
                          '${widget.state.engine.headerCall(_callText)}; '
                          '<MYCALL> in messages sends $_callText'
                    : null,
                helperMaxLines: 3,
              ),
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _grid,
              inputFormatters: [
                FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9]')),
                LengthLimitingTextInputFormatter(8),
              ],
              decoration: InputDecoration(
                labelText: 'Grid square',
                hintText: 'optional, e.g. FN31 or FN31pr',
                border: const OutlineInputBorder(),
                errorText: _grid.text.isNotEmpty && !_gridOk
                    ? 'Maidenhead locator, 4 or 6 characters, e.g. FN31pr'
                    : null,
              ),
            ),
            const SizedBox(height: 12),
            Text(
              'Band plan (bands and frequency presets)',
              style: TextStyle(color: scheme.onSurfaceVariant),
            ),
            const SizedBox(height: 4),
            SegmentedButton<bool>(
              segments: const [
                ButtonSegment(value: false, label: Text('US (ARRL)')),
                // Greyed out until other regions are added.
                ButtonSegment(
                  value: true,
                  label: Text('IARU Region 1 (later)'),
                  enabled: false,
                ),
              ],
              selected: {_iaru},
              onSelectionChanged: (v) => setState(() => _iaru = v.first),
            ),
            const SizedBox(height: 24),
            Text('Audio', style: Theme.of(context).textTheme.titleMedium),
            Text(
              'For a radio interface such as an AIOC or DigiRig, choose it '
              'for both. Automatic follows the phone, which may keep using '
              'its own microphone.',
              style: TextStyle(color: scheme.onSurfaceVariant),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Input (from the radio)'),
              trailing: DropdownButton<String>(
                key: const ValueKey('inputDevice'),
                value: _input,
                items: _deviceItems(true, _input),
                onChanged: (v) => setState(() => _input = v ?? _input),
              ),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Output (to the radio)'),
              trailing: DropdownButton<String>(
                key: const ValueKey('outputDevice'),
                value: _output,
                items: _deviceItems(false, _output),
                onChanged: (v) => setState(() => _output = v ?? _output),
              ),
            ),
            SwitchListTile(
              key: const ValueKey('callAlert'),
              contentPadding: EdgeInsets.zero,
              title: const Text('Ding when my call sign is received'),
              subtitle: Text(
                _output == 'builtin:'
                    ? 'Not while the phone speaker is the output to the radio'
                    : 'Plays on the phone speaker, not to the radio',
              ),
              value: _callAlert,
              onChanged: (v) => setState(() => _callAlert = v),
            ),
            const SizedBox(height: 24),
            Text('Transmitter', style: Theme.of(context).textTheme.titleMedium),
            ListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Carrier frequency'),
              subtitle: Slider(
                min: 1000,
                max: 3000,
                divisions: 40,
                value: _carrier.toDouble(),
                label: '$_carrier Hz',
                onChanged: (v) => setState(() => _carrier = v.round()),
              ),
              trailing: Text('$_carrier Hz'),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Leading noise'),
              subtitle: const Text('Gives the radio\'s VOX time to key up'),
              trailing: DropdownButton<int>(
                value: _noise,
                items: [
                  for (final e in noiseChoices.entries)
                    DropdownMenuItem(value: e.key, child: Text(e.value)),
                ],
                onChanged: (v) => setState(() => _noise = v ?? _noise),
              ),
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Fancy header'),
              subtitle: const Text('Shows your call sign in the waterfall'),
              value: _fancy,
              onChanged: (v) => setState(() => _fancy = v),
            ),
            const SizedBox(height: 8),
            Text(
              'Push to talk over USB is not available in the phone app yet; use the radio\'s VOX.',
              style: TextStyle(color: scheme.onSurfaceVariant),
            ),
            const SizedBox(height: 24),
            Text('Appearance', style: Theme.of(context).textTheme.titleMedium),
            ListTile(
              contentPadding: EdgeInsets.zero,
              title: const Text('Mode'),
              trailing: DropdownButton<Appearance>(
                value: _appearance,
                items: [
                  for (final a in Appearance.values)
                    DropdownMenuItem(value: a, child: Text(a.label)),
                ],
                onChanged: (v) =>
                    setState(() => _appearance = v ?? _appearance),
              ),
            ),
            const SizedBox(height: 24),
            Text('Debugging', style: Theme.of(context).textTheme.titleMedium),
            SwitchListTile(
              key: const ValueKey('debugMode'),
              contentPadding: EdgeInsets.zero,
              title: const Text('Debugging mode'),
              subtitle: const Text(
                'Explains why a reception failed (signal quality, level, '
                'likely causes) and records receptions to share from the menu',
              ),
              value: _debugMode,
              onChanged: (v) => setState(() => _debugMode = v),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              enabled: _debugMode,
              title: const Text('Record'),
              trailing: DropdownButton<RecordingMode>(
                key: const ValueKey('recordMode'),
                value: _recordMode,
                items: const [
                  DropdownMenuItem(
                    value: RecordingMode.failed,
                    child: Text('Failed receptions'),
                  ),
                  DropdownMenuItem(
                    value: RecordingMode.all,
                    child: Text('All receptions'),
                  ),
                  DropdownMenuItem(
                    value: RecordingMode.off,
                    child: Text('Nothing'),
                  ),
                ],
                onChanged: _debugMode
                    ? (v) => setState(() => _recordMode = v ?? _recordMode)
                    : null,
              ),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              enabled: _recording,
              title: const Text('Keep at most'),
              trailing: DropdownButton<int>(
                key: const ValueKey('maxRecordings'),
                value: _maxRecordings,
                items: [
                  for (final n in _choices(recordingChoices, _maxRecordings))
                    DropdownMenuItem(value: n, child: Text('$n recordings')),
                ],
                onChanged: _recording
                    ? (v) =>
                          setState(() => _maxRecordings = v ?? _maxRecordings)
                    : null,
              ),
            ),
            ListTile(
              contentPadding: EdgeInsets.zero,
              enabled: _recording,
              title: const Text('Use at most'),
              subtitle: const Text('The oldest recordings go first'),
              trailing: DropdownButton<int>(
                key: const ValueKey('maxMegabytes'),
                value: _maxMegabytes,
                items: [
                  for (final n in _choices(megabyteChoices, _maxMegabytes))
                    DropdownMenuItem(value: n, child: Text('$n MB')),
                ],
                onChanged: _recording
                    ? (v) => setState(() => _maxMegabytes = v ?? _maxMegabytes)
                    : null,
              ),
            ),
          ],
        ),
      ),
    );
  }
}

/// Recording limits offered in Settings → Debugging. Each recording is
/// about 50-100 KB.
const recordingChoices = [20, 50, 100, 200, 500, 1000, 5000];
const megabyteChoices = [10, 25, 50, 100, 250, 500, 1000];
