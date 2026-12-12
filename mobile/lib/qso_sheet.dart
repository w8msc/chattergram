// Log QSO form (ham): the other station, UTC date and times, reports and
// their grid square, written to the ADIF log like the desktop's QSO row.

import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

import 'app_state.dart';
import 'settings.dart';

class QsoSheet extends StatefulWidget {
  const QsoSheet({super.key, required this.state});

  final AppState state;

  @override
  State<QsoSheet> createState() => _QsoSheetState();
}

String _date(DateTime? t) =>
    t == null ? '' : t.toIso8601String().substring(0, 10);

String _time(DateTime? t) =>
    t == null ? '' : t.toIso8601String().substring(11, 19);

class _QsoSheetState extends State<QsoSheet> {
  AppState get state => widget.state;

  late final _call = TextEditingController(text: state.otherCall);
  late final _date_ = TextEditingController(text: _date(state.qsoStart));
  late final _start = TextEditingController(text: _time(state.qsoStart));
  late final _end = TextEditingController(text: _time(state.qsoEnd));
  late final _rstSent = TextEditingController(text: state.rstSent);
  late final _rstRcvd = TextEditingController(text: state.rstRcvd);
  late final _grid = TextEditingController(text: state.theirGrid);
  // The frequency in use: logged as FREQ, and kept for the next QSO.
  late final _freq = TextEditingController(
    text: state.settings.freqMhz > 0 ? formatMhz(state.settings.freqMhz) : '',
  );
  String? _error;

  double get _mhz =>
      double.tryParse(_freq.text.trim().replaceAll(',', '.')) ?? 0;

  /// The band logged: the one the typed frequency lies in ('' if none), or
  /// with no frequency the one chosen on the main screen.
  String get _band => _freq.text.trim().isEmpty
      ? state.settings.band
      : state.engine.adifBand(_mhz);

  @override
  void dispose() {
    // Keep what was typed for the next time the form opens.
    state.rstSent = _rstSent.text.trim();
    state.rstRcvd = _rstRcvd.text.trim();
    state.theirGrid = _grid.text.trim();
    for (final c in [
      _call,
      _date_,
      _start,
      _end,
      _rstSent,
      _rstRcvd,
      _grid,
      _freq,
    ]) {
      c.dispose();
    }
    super.dispose();
  }

  void _startNow() {
    final now = DateTime.now().toUtc();
    setState(() {
      _date_.text = _date(now);
      _start.text = _time(now);
    });
  }

  void _endNow() {
    final now = DateTime.now().toUtc();
    setState(() {
      if (_date_.text.trim().isEmpty) _date_.text = _date(now);
      _end.text = _time(now);
    });
  }

  Future<void> _log() async {
    // The QSO ends when it is logged; a blank date or start means it also
    // started now.
    final now = DateTime.now().toUtc();
    final end = DateTime.utc(
      now.year,
      now.month,
      now.day,
      now.hour,
      now.minute,
      now.second,
    );
    if (_date_.text.trim().isEmpty) _date_.text = _date(end);
    if (_start.text.trim().isEmpty) _start.text = _time(end);
    _end.text = _time(end);
    _date_.text = normalizeQsoDate(_date_.text);
    _start.text = normalizeQsoTime(_start.text);
    final start = parseQsoTime(_date_.text, _start.text);
    String? error;
    if (start == null) {
      error =
          'Enter the date as YYYY-MM-DD and the start time as HH:MM:SS (UTC)';
    } else if (_freq.text.trim().isNotEmpty && _band.isEmpty) {
      error =
          '${_freq.text} MHz is not in an amateur band; correct it or leave it blank';
    } else {
      final (band, mhz) = (_band, _mhz);
      if (band != state.settings.band || mhz != state.settings.freqMhz) {
        await state.setBandAndFrequency(band, mhz);
      }
      error = await state.logQso(
        call: _call.text.trim(),
        start: start,
        end: end,
        rstSent: _rstSent.text,
        rstRcvd: _rstRcvd.text,
        grid: _grid.text.trim(),
      );
    }
    if (!mounted) return;
    if (error != null) {
      setState(() => _error = error);
      return;
    }
    _rstSent.clear();
    _rstRcvd.clear();
    _grid.clear();
    Navigator.pop(context);
  }

  void _clear() {
    state.clearQso();
    setState(() {
      for (final c in [
        _call,
        _date_,
        _start,
        _end,
        _rstSent,
        _rstRcvd,
        _grid,
      ]) {
        c.clear();
      }
      _error = null;
    });
  }

  @override
  Widget build(BuildContext context) {
    final band = _band;
    final bandNote = _freq.text.trim().isEmpty
        ? 'Band: ${band.isEmpty ? 'not set' : band} (set on the main screen)'
        : band.isEmpty
        ? 'Not in an amateur band'
        : 'Band: $band (from the frequency)';
    InputDecoration box(String label, [String? hint]) => InputDecoration(
      labelText: label,
      hintText: hint,
      border: const OutlineInputBorder(),
      isDense: true,
    );
    final timeChars = [
      FilteringTextInputFormatter.allow(RegExp('[0-9:]')),
      LengthLimitingTextInputFormatter(8),
    ];
    final rstChars = [
      FilteringTextInputFormatter.allow(RegExp('[-+0-9]')),
      LengthLimitingTextInputFormatter(4),
    ];
    return Padding(
      padding: EdgeInsets.fromLTRB(
        16,
        0,
        16,
        16 + MediaQuery.viewInsetsOf(context).bottom,
      ),
      child: SingleChildScrollView(
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(
              'Log QSO (UTC)',
              style: Theme.of(context).textTheme.titleLarge,
            ),
            const SizedBox(height: 12),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _call,
                    textCapitalization: TextCapitalization.characters,
                    inputFormatters: callSignFormatters(),
                    decoration: box('Call'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: TextField(
                    controller: _grid,
                    inputFormatters: [
                      FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9]')),
                      LengthLimitingTextInputFormatter(6),
                    ],
                    decoration: box('Their grid', 'e.g. JO62qm'),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 8),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _date_,
                    keyboardType: TextInputType.datetime,
                    inputFormatters: [
                      FilteringTextInputFormatter.allow(RegExp('[0-9-]')),
                      LengthLimitingTextInputFormatter(10),
                    ],
                    decoration: box('Date', 'yyyy-mm-dd'),
                    onEditingComplete: () =>
                        _date_.text = normalizeQsoDate(_date_.text),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: TextField(
                    controller: _freq,
                    keyboardType: const TextInputType.numberWithOptions(
                      decimal: true,
                    ),
                    inputFormatters: [
                      FilteringTextInputFormatter.allow(RegExp('[0-9.,]')),
                      LengthLimitingTextInputFormatter(11),
                    ],
                    decoration: box('Frequency (MHz)', 'e.g. 145.530'),
                    onChanged: (_) => setState(() {}),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 8),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _start,
                    keyboardType: TextInputType.datetime,
                    inputFormatters: timeChars,
                    decoration: box('Start', 'hh:mm:ss'),
                    onEditingComplete: () =>
                        _start.text = normalizeQsoTime(_start.text),
                  ),
                ),
                TextButton(onPressed: _startNow, child: const Text('Now')),
                Expanded(
                  child: TextField(
                    controller: _end,
                    keyboardType: TextInputType.datetime,
                    inputFormatters: timeChars,
                    decoration: box('End', 'hh:mm:ss'),
                    onEditingComplete: () =>
                        _end.text = normalizeQsoTime(_end.text),
                  ),
                ),
                TextButton(onPressed: _endNow, child: const Text('Now')),
              ],
            ),
            const SizedBox(height: 8),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _rstSent,
                    keyboardType: TextInputType.text,
                    inputFormatters: rstChars,
                    decoration: box('RST sent', 'e.g. 59'),
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: TextField(
                    controller: _rstRcvd,
                    keyboardType: TextInputType.text,
                    inputFormatters: rstChars,
                    decoration: box('RST rcvd', 'e.g. 57'),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 8),
            Text(
              bandNote,
              style: TextStyle(
                color: Theme.of(context).colorScheme.onSurfaceVariant,
              ),
            ),
            if (_error != null) ...[
              const SizedBox(height: 8),
              Text(
                _error!,
                style: TextStyle(color: Theme.of(context).colorScheme.error),
              ),
            ],
            const SizedBox(height: 12),
            Row(
              mainAxisAlignment: MainAxisAlignment.end,
              children: [
                TextButton(onPressed: _clear, child: const Text('Clear')),
                const SizedBox(width: 8),
                TextButton(
                  onPressed: () => Navigator.pop(context),
                  child: const Text('Cancel'),
                ),
                const SizedBox(width: 8),
                FilledButton(onPressed: _log, child: const Text('Log QSO')),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
