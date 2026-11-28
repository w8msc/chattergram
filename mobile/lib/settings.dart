// Persistent settings (shared_preferences), with the same rules as the
// desktop app: call sign and a grid square of at least 4 characters are
// required before transmitting.

import 'dart:convert';

import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'macros.dart';

final _callPattern = RegExp(r'^[A-Za-z0-9 ]{1,9}$');
final _gridPattern = RegExp(
  r'^[A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?$',
);

/// Same rules as validate_call_sign() in core/modem.cc.
bool validCallSign(String call) =>
    _callPattern.hasMatch(call) && call.trim().isNotEmpty;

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

/// Call signs are always upper case: converts as they are typed or pasted.
class UpperCaseFormatter extends TextInputFormatter {
  const UpperCaseFormatter();

  @override
  TextEditingValue formatEditUpdate(
    TextEditingValue oldValue,
    TextEditingValue newValue,
  ) => newValue.copyWith(text: newValue.text.toUpperCase());
}

/// Input formatters for a call sign field: letters, digits and spaces, up to
/// 9 characters, upper case.
List<TextInputFormatter> callSignFormatters() => [
  FilteringTextInputFormatter.allow(RegExp('[A-Za-z0-9 ]')),
  LengthLimitingTextInputFormatter(9),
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

/// Which radio service the station transmits on; decides what must be set
/// before transmitting (as in the desktop app).
enum RadioService {
  ham('Ham', 'Amateur radio'),
  gmrs('GMRS', 'GMRS'),
  frs('FRS', 'FRS');

  const RadioService(this.short, this.long);
  final String short;
  final String long;
}

/// Sent in the header by FRS stations without a call sign.
const anonymousCall = 'ANONYMOUS';

/// Where each service's macros are stored; 'macros' is ham's, as before.
String _macroKey(RadioService r) => switch (r) {
  RadioService.ham => 'macros',
  RadioService.gmrs => 'gmrsMacros',
  RadioService.frs => 'frsMacros',
};

class Settings {
  RadioService service = RadioService.ham;

  /// The station's call sign per service, since the licences differ (a ham
  /// call, a GMRS call). Empty = none; FRS then sends ANONYMOUS.
  final Map<RadioService, String> callSigns = {
    for (final r in RadioService.values) r: '',
  };

  /// The call sign of the selected service.
  String get callSign => callSigns[service]!;
  set callSign(String call) => callSigns[service] = call;
  String grid = '';
  int carrier = 1500;
  int noiseSymbols = 6;
  bool fancyHeader = false;

  /// Each service has its own macros.
  final Map<RadioService, List<Macro>> macroSets = {
    for (final r in RadioService.values)
      r: defaultMacros(ham: r == RadioService.ham),
  };

  /// The macros of the selected service.
  List<Macro> get macros => macroSets[service]!;
  set macros(List<Macro> m) => macroSets[service] = m;

  /// FRS and GMRS channel, kept per service, e.g. '15R'; empty = not set.
  final Map<RadioService, String> channels = {
    RadioService.gmrs: '',
    RadioService.frs: '',
  };

  /// The channel of the selected service ('' for ham, which uses bands).
  String get channel => channels[service] ?? '';
  set channel(String name) {
    if (service != RadioService.ham) channels[service] = name;
  }

  /// The grid square, which only ham uses (macros, display).
  String get stationGrid => service == RadioService.ham ? grid : '';

  /// Ham: call sign and grid square; GMRS: call sign; FRS: nothing.
  List<String> get stationMissing => [
    if (service != RadioService.frs && !validCallSign(callSign)) 'call sign',
    if (service == RadioService.ham && !validStationGrid(grid)) 'grid square',
  ];

  /// The call sign sent in the header: the station's own, or ANONYMOUS for
  /// an FRS station without one.
  String get txCallSign => callSign.isEmpty && service == RadioService.frs
      ? anonymousCall
      : callSign;

  bool get stationComplete => stationMissing.isEmpty;

  static Future<Settings> load() async {
    final p = await SharedPreferences.getInstance();
    final s = Settings()
      ..service = RadioService.values.firstWhere(
        (r) => r.name == p.getString('service'),
        orElse: () => RadioService.ham,
      )
      ..grid = normalizeGrid(p.getString('grid') ?? '')
      ..carrier = p.getInt('carrier') ?? 1500
      ..noiseSymbols = p.getInt('noiseSymbols') ?? 6
      ..fancyHeader = p.getBool('fancyHeader') ?? false;
    // 'callSign' is the ham call (the only one before 0.1.6). Until then a
    // GMRS or FRS call overwrote it, so a store from then whose service is
    // GMRS or FRS holds that service's call: move it there.
    final keys = {
      RadioService.ham: 'callSign',
      RadioService.gmrs: 'gmrsCallSign',
      RadioService.frs: 'frsCallSign',
    };
    for (final r in RadioService.values) {
      s.callSigns[r] = (p.getString(keys[r]!) ?? '').trim().toUpperCase();
    }
    if (!p.containsKey('gmrsCallSign') &&
        !p.containsKey('frsCallSign') &&
        s.service != RadioService.ham) {
      s.callSigns[s.service] = s.callSigns[RadioService.ham]!;
      s.callSigns[RadioService.ham] = '';
    }
    // Empty means no call sign (FRS then sends ANONYMOUS).
    for (final r in RadioService.values) {
      final c = s.callSigns[r]!;
      if (!validCallSign(c) || c == anonymousCall) s.callSigns[r] = '';
    }
    if (s.grid.isNotEmpty && !_gridPattern.hasMatch(s.grid)) s.grid = '';
    s.channels[RadioService.gmrs] = p.getString('gmrsChannel') ?? '';
    s.channels[RadioService.frs] = p.getString('frsChannel') ?? '';
    if (s.carrier < 1000 || s.carrier > 3000) s.carrier = 1500;
    s.carrier -= s.carrier % 50;
    if (!noiseChoices.containsKey(s.noiseSymbols)) s.noiseSymbols = 6;
    for (final r in RadioService.values) {
      final m = p.getString(_macroKey(r));
      if (m == null) continue;
      try {
        final list = [
          for (final j in jsonDecode(m) as List)
            Macro.fromJson(j as Map<String, dynamic>),
        ];
        while (list.length < macroCount) {
          list.add(const Macro());
        }
        s.macroSets[r] = list.take(macroCount).toList();
      } on FormatException {
        // keep the defaults
      }
    }
    return s;
  }

  Future<void> save() async {
    final p = await SharedPreferences.getInstance();
    await p.setString('service', service.name);
    await p.setString('callSign', callSigns[RadioService.ham]!);
    await p.setString('gmrsCallSign', callSigns[RadioService.gmrs]!);
    await p.setString('frsCallSign', callSigns[RadioService.frs]!);
    await p.setString('grid', grid);
    await p.setString('gmrsChannel', channels[RadioService.gmrs]!);
    await p.setString('frsChannel', channels[RadioService.frs]!);
    await p.setInt('carrier', carrier);
    await p.setInt('noiseSymbols', noiseSymbols);
    await p.setBool('fancyHeader', fancyHeader);
    for (final r in RadioService.values) {
      await p.setString(
        _macroKey(r),
        jsonEncode([for (final m in macroSets[r]!) m.toJson()]),
      );
    }
  }
}
