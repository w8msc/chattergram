// Persistent settings (shared_preferences), with the same rules as the
// desktop app: call sign and a grid square of at least 4 characters are
// required before transmitting.

import 'dart:convert';

import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'macros.dart';
import 'native.dart';

final _callPattern = RegExp(r'^[A-Za-z0-9 ]{1,9}$');
final _slashCallPattern = RegExp(r'^[A-Za-z0-9]+(/[A-Za-z0-9]+)+$');
final _gridPattern = RegExp(
  r'^[A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?$',
);

/// Same rules as validate_call_sign() in core/modem.cc (native_test checks
/// that they agree): up to 9 of A-Z, 0-9 and spaces, or with a slash
/// (W8MSC/P, VE3/W8MSC) up to 15 with no spaces or empty parts and a base
/// call of at most 9. Only the base call goes into the header.
bool validCallSign(String call) {
  if (!call.contains('/')) {
    return _callPattern.hasMatch(call) && call.trim().isNotEmpty;
  }
  if (call.length > 15 || !_slashCallPattern.hasMatch(call)) return false;
  // The base call: the longest part with a digit, else the longest part;
  // the earlier part on a tie.
  var base = '';
  var baseDigit = false;
  for (final part in call.split('/')) {
    final digit = part.contains(RegExp('[0-9]'));
    if ((digit && !baseDigit) ||
        (digit == baseDigit && part.length > base.length)) {
      base = part;
      baseDigit = digit;
    }
  }
  return base.length <= 9;
}

/// Tidies a typed QSO date as the desktop does: "20261128" -> "2026-11-28".
/// Anything without 8 digits is returned trimmed, so it can be flagged.
String normalizeQsoDate(String text) {
  final d = text.replaceAll(RegExp('[^0-9]'), '');
  if (d.length != 8) return text.trim();
  return '${d.substring(0, 4)}-${d.substring(4, 6)}-${d.substring(6, 8)}';
}

/// "1430" -> "14:30:00", "143005" -> "14:30:05"; otherwise trimmed.
String normalizeQsoTime(String text) {
  var d = text.replaceAll(RegExp('[^0-9]'), '');
  if (d.length == 4) d += '00';
  if (d.length != 6) return text.trim();
  return '${d.substring(0, 2)}:${d.substring(2, 4)}:${d.substring(4, 6)}';
}

/// UTC date and time from normalized fields, or null if not a real time.
DateTime? parseQsoTime(String date, String time) {
  final m = RegExp(r'^(\d{4})-(\d\d)-(\d\d)$').firstMatch(date);
  final t = RegExp(r'^(\d\d):(\d\d):(\d\d)$').firstMatch(time);
  if (m == null || t == null) return null;
  final v = [for (var i = 1; i <= 3; ++i) int.parse(m.group(i)!)];
  final w = [for (var i = 1; i <= 3; ++i) int.parse(t.group(i)!)];
  if (w[0] > 23 || w[1] > 59 || w[2] > 59) return null;
  final r = DateTime.utc(v[0], v[1], v[2], w[0], w[1], w[2]);
  // DateTime rolls 2026-02-30 over to March; reject that.
  if (r.month != v[1] || r.day != v[2]) return null;
  return r;
}

/// The other station's grid square in the QSO log: 2, 4 or 6 characters.
bool validTheirGrid(String grid) =>
    grid.length <= 6 && _gridPattern.hasMatch(grid);

/// A grid square good enough to transmit with: 4, 6 or 8 characters.
bool validStationGrid(String grid) =>
    grid.length >= 4 && _gridPattern.hasMatch(grid);

/// FN31PR -> FN31pr, as the desktop app stores it.
String normalizeGrid(String grid) {
  String mid(int from, [int? count]) {
    if (grid.length <= from) return '';
    final end = count == null || from + count > grid.length
        ? grid.length
        : from + count;
    return grid.substring(from, end);
  }

  return mid(0, 2).toUpperCase() + mid(2, 2) + mid(4, 2).toLowerCase() + mid(6);
}

/// MHz with at least 3 decimals, more when needed: "145.530", "14.0705".
String formatMhz(double mhz) {
  var f = mhz.toStringAsFixed(6);
  while (f.endsWith('0') && f.length - f.indexOf('.') > 4) {
    f = f.substring(0, f.length - 1);
  }
  return f;
}

/// Call signs are always upper case: converts as they are typed or pasted.
class UpperCaseFormatter extends TextInputFormatter {
  const UpperCaseFormatter();

  @override
  TextEditingValue formatEditUpdate(
    TextEditingValue oldValue,
    TextEditingValue newValue,
  ) => newValue.copyWith(text: newValue.text.toUpperCase());
}

/// Input formatters for a call sign field: letters, digits, spaces and /
/// (W8MSC/P, VE3/W8MSC), up to 15 characters, upper case.
List<TextInputFormatter> callSignFormatters() => [
  FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9 /]')),
  LengthLimitingTextInputFormatter(15),
  const UpperCaseFormatter(),
];

const noiseChoices = <int, String>{
  0: 'None',
  1: '¼ s',
  3: '½ s',
  6: '1 s',
  11: '2 s',
  22: '4 s',
};

/// Light or dark mode: the desktop app's choices, saved under the same names.
enum Appearance {
  system('Same as system'),
  light('Light'),
  dark('Dark');

  const Appearance(this.label);
  final String label;

  static Appearance fromName(String? name) =>
      values.firstWhere((a) => a.name == name, orElse: () => Appearance.system);
}

class Settings {
  String callSign = '';
  String grid = '';
  int carrier = 1500;
  int noiseSymbols = 6;
  bool fancyHeader = false;
  Appearance appearance = Appearance.system;
  List<Macro> macros = defaultMacros();

  /// Audio devices by key (audio_devices.dart); empty = the phone's choice.
  String inputDevice = '';
  String outputDevice = '';

  /// Ding when a received message names our call sign (core/call_alert).
  /// It plays on the phone's own speaker, never on the radio's output.
  bool callAlert = true;

  /// Debugging mode: explain each reception (signal quality, level,
  /// likely causes) and record receptions (AppState.recordingsDir) as
  /// [recordMode] says, keeping at most [maxRecordings] and [maxMegabytes].
  bool debugMode = false;
  RecordingMode recordMode = RecordingMode.failed;
  int maxRecordings = 200;
  int maxMegabytes = 100;

  /// Band plan (US/ARRL or IARU Region 1), band and dial frequency for the
  /// main screen's presets and the ADIF log's BAND and FREQ.
  bool iaruPlan = false;
  String band = ''; // ADIF band, e.g. "2m"; empty = not set
  double freqMhz = 0; // 0 = not set

  /// Whether the main screen shows the waterfall; its button in the top bar
  /// saves this with [setShowWaterfall].
  bool showWaterfall = true;

  /// The operator notice version accepted at start, 0 = none. Saved only by
  /// [acceptNotice], so saving settings can't reset it.
  int noticeAccepted = 0;

  List<String> get stationMissing => [
    if (!validCallSign(callSign)) 'call sign',
    // Optional, but one that is set must be usable.
    if (grid.isNotEmpty && !validStationGrid(grid)) 'grid square',
  ];

  bool get stationComplete => stationMissing.isEmpty;

  static Future<Settings> load() async {
    final p = await SharedPreferences.getInstance();
    // Ham only. The GMRS/FRS settings of 0.1.4-0.1.14 ('service',
    // 'gmrsCallSign', 'gmrsMacros', ...) are left untouched and ignored.
    final s = Settings()
      ..callSign = (p.getString('callSign') ?? '').trim().toUpperCase()
      ..grid = normalizeGrid(p.getString('grid') ?? '')
      ..carrier = p.getInt('carrier') ?? 1500
      ..noiseSymbols = p.getInt('noiseSymbols') ?? 6
      ..fancyHeader = p.getBool('fancyHeader') ?? false
      ..appearance = Appearance.fromName(p.getString('appearance'))
      // Only frequencies open to US amateurs for now: a saved Region 1
      // choice falls back to the US plan.
      ..iaruPlan = false
      ..band = p.getString('band') ?? ''
      ..freqMhz = p.getDouble('radioFrequency') ?? 0
      ..noticeAccepted = p.getInt('noticeAccepted') ?? 0
      ..inputDevice = p.getString('inputDevice') ?? ''
      ..outputDevice = p.getString('outputDevice') ?? ''
      ..callAlert = p.getBool('callAlert') ?? true
      ..debugMode = p.getBool('debugMode') ?? false
      ..recordMode = RecordingMode.values.firstWhere(
        (m) => m.name == p.getString('recordMode'),
        orElse: () => RecordingMode.failed,
      )
      ..maxRecordings = p.getInt('maxRecordings') ?? 200
      ..maxMegabytes = p.getInt('maxMegabytes') ?? 100
      ..showWaterfall = p.getBool('showWaterfall') ?? true;
    // "ANONYMOUS" was Rattlegram's placeholder, not a call sign.
    if (!validCallSign(s.callSign) || s.callSign == 'ANONYMOUS') {
      s.callSign = '';
    }
    if (s.grid.isNotEmpty && !_gridPattern.hasMatch(s.grid)) s.grid = '';
    if (s.freqMhz < 0 || s.freqMhz > 300000) s.freqMhz = 0;
    if (s.carrier < 1000 || s.carrier > 3000) s.carrier = 1500;
    s.carrier -= s.carrier % 50;
    if (!noiseChoices.containsKey(s.noiseSymbols)) s.noiseSymbols = 6;
    final m = p.getString('macros');
    if (m != null) {
      try {
        final list = [
          for (final j in jsonDecode(m) as List)
            Macro.fromJson(j as Map<String, dynamic>),
        ];
        while (list.length < macroCount) {
          list.add(const Macro());
        }
        s.macros = list.take(macroCount).toList();
      } on FormatException {
        // keep the defaults
      }
    }
    return s;
  }

  /// Remembers that [version] of the operator notice was accepted.
  Future<void> acceptNotice(int version) async {
    noticeAccepted = version;
    final p = await SharedPreferences.getInstance();
    await p.setInt('noticeAccepted', version);
  }

  Future<void> setShowWaterfall(bool show) async {
    showWaterfall = show;
    final p = await SharedPreferences.getInstance();
    await p.setBool('showWaterfall', show);
  }

  Future<void> save() async {
    final p = await SharedPreferences.getInstance();
    await p.setString('callSign', callSign);
    await p.setString('grid', grid);
    await p.setString('bandPlan', iaruPlan ? 'IARU_R1' : 'US');
    await p.setString('band', band);
    await p.setDouble('radioFrequency', freqMhz);
    await p.setInt('carrier', carrier);
    await p.setInt('noiseSymbols', noiseSymbols);
    await p.setBool('fancyHeader', fancyHeader);
    await p.setString('appearance', appearance.name);
    await p.setString('inputDevice', inputDevice);
    await p.setString('outputDevice', outputDevice);
    await p.setBool('callAlert', callAlert);
    await p.setBool('debugMode', debugMode);
    await p.setString('recordMode', recordMode.name);
    await p.setInt('maxRecordings', maxRecordings);
    await p.setInt('maxMegabytes', maxMegabytes);
    await p.setString(
      'macros',
      jsonEncode([for (final m in macros) m.toJson()]),
    );
  }
}
