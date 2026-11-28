// Settings: station (required before transmitting) and transmitter.

import 'package:material_ui/material_ui.dart';
import 'package:flutter/services.dart';

import 'app_state.dart';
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
  late RadioService _service = widget.state.settings.service;
  // Each service has its own call sign; the field shows _service's, and
  // edits to the others are kept here until Save.
  late final _calls = Map.of(widget.state.settings.callSigns);
  late int _carrier = widget.state.settings.carrier;
  late int _noise = widget.state.settings.noiseSymbols;
  late bool _fancy = widget.state.settings.fancyHeader;

  @override
  void initState() {
    super.initState();
    _call.addListener(() => setState(() {}));
    _grid.addListener(() => setState(() {}));
  }

  @override
  void dispose() {
    _call.dispose();
    _grid.dispose();
    super.dispose();
  }

  String get _callText => _call.text.trim().toUpperCase();

  bool get _callOk => validCallSign(_callText);

  bool get _gridOk => validStationGrid(_grid.text);

  // Empty fields may be saved (transmit stays locked), half-typed ones not.
  // The grid field is only shown (and checked) for ham.
  bool get _canSave =>
      (_callText.isEmpty || _callOk) &&
      (_service != RadioService.ham || _grid.text.isEmpty || _gridOk);

  Future<void> _save() async {
    final s = widget.state.settings
      ..service = _service
      ..callSigns.addAll(_calls)
      ..callSign = _callText
      // A half-typed grid left behind when switching away from ham is dropped.
      ..grid = _grid.text.isEmpty || _gridOk
          ? normalizeGrid(_grid.text)
          : widget.state.settings.grid
      ..carrier = _carrier
      ..noiseSymbols = _noise
      ..fancyHeader = _fancy;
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
    final draft = Settings()
      ..service = _service
      ..callSign = _callOk ? _callText : ''
      ..grid = _gridOk ? _grid.text : '';
    final ham = _service == RadioService.ham;
    final frs = _service == RadioService.frs;
    final complete =
        draft.stationComplete &&
        (_callText.isEmpty || _callOk) &&
        (!ham || _grid.text.isEmpty || _gridOk);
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
            SegmentedButton<RadioService>(
              segments: [
                for (final r in RadioService.values)
                  ButtonSegment(value: r, label: Text(r.short)),
              ],
              selected: {_service},
              onSelectionChanged: (v) => setState(() {
                _calls[_service] = _callText;
                _service = v.first;
                _call.text = _calls[_service]!;
              }),
            ),
            const SizedBox(height: 4),
            Text(
              ham
                  ? 'Ham needs your call sign and grid square.'
                  : frs
                  ? 'FRS needs nothing; without a call sign messages are sent as $anonymousCall.'
                  : 'GMRS needs your call sign.',
              style: TextStyle(color: scheme.onSurfaceVariant),
            ),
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
                                  '${draft.txCallSign == anonymousCall ? ' Messages are sent as $anonymousCall.' : ''}'
                            : ham
                            ? 'Your call sign and grid square (4 or 6 characters) are required before ChatterGram will transmit on ham bands. '
                                  'They are saved on this phone and only need to be entered once.'
                            : 'Your call sign is required before ChatterGram will transmit on GMRS. '
                                  'It is saved on this phone and only needs to be entered once.',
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
                hintText: frs
                    ? 'optional; sent as $anonymousCall if empty'
                    : 'required, e.g. N0CALL',
                border: const OutlineInputBorder(),
                errorText: _callText.isNotEmpty && !_callOk
                    ? 'Letters and digits, up to 9'
                    : null,
              ),
            ),
            // The grid square is ham only.
            if (ham) ...[
              const SizedBox(height: 12),
              TextField(
                controller: _grid,
                inputFormatters: [
                  FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9]')),
                  LengthLimitingTextInputFormatter(8),
                ],
                decoration: InputDecoration(
                  labelText: 'Grid square',
                  hintText: 'required, e.g. FN31 or FN31pr',
                  border: const OutlineInputBorder(),
                  errorText: _grid.text.isNotEmpty && !_gridOk
                      ? 'Maidenhead locator, 4 or 6 characters, e.g. FN31pr'
                      : null,
                ),
              ),
            ],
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
              'Push to talk over USB is not available on Android yet; use the radio\'s VOX.',
              style: TextStyle(color: scheme.onSurfaceVariant),
            ),
          ],
        ),
      ),
    );
  }
}
