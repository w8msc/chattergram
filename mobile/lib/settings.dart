// Persistent settings (shared_preferences), with the same rules as the
// desktop app: call sign and a grid square of at least 4 characters are
// required before transmitting.

import 'dart:convert';

import 'package:shared_preferences/shared_preferences.dart';

import 'macros.dart';

final _callPattern = RegExp(r'^[A-Za-z0-9 ]{1,9}$');
final _gridPattern = RegExp(r'^[A-Ra-r]{2}([0-9]{2}([A-Xa-x]{2}([0-9]{2})?)?)?$');

/// Same rules as validate_call_sign() in core/modem.cc.
bool validCallSign(String call) => _callPattern.hasMatch(call) && call.trim().isNotEmpty;

/// A grid square good enough to transmit with: 4, 6 or 8 characters.
bool validStationGrid(String grid) => grid.length >= 4 && _gridPattern.hasMatch(grid);

/// FN31PR -> FN31pr, as the desktop app stores it.
String normalizeGrid(String grid) {
  String mid(int from, [int? count]) {
    if (grid.length <= from) return '';
    final end = count == null || from + count > grid.length ? grid.length : from + count;
    return grid.substring(from, end);
  }

  return mid(0, 2).toUpperCase() + mid(2, 2) + mid(4, 2).toLowerCase() + mid(6);
}

const noiseChoices = <int, String>{0: 'None', 1: '¼ s', 3: '½ s', 6: '1 s', 11: '2 s', 22: '4 s'};

class Settings {
  String callSign = '';
  String grid = '';
  int carrier = 1500;
  int noiseSymbols = 6;
  bool fancyHeader = false;
  List<Macro> macros = defaultMacros();

  List<String> get stationMissing => [
        if (!validCallSign(callSign)) 'call sign',
        if (!validStationGrid(grid)) 'grid square',
      ];

  bool get stationComplete => stationMissing.isEmpty;

  static Future<Settings> load() async {
    final p = await SharedPreferences.getInstance();
    final s = Settings()
      ..callSign = (p.getString('callSign') ?? '').trim().toUpperCase()
      ..grid = normalizeGrid(p.getString('grid') ?? '')
      ..carrier = p.getInt('carrier') ?? 1500
      ..noiseSymbols = p.getInt('noiseSymbols') ?? 6
      ..fancyHeader = p.getBool('fancyHeader') ?? false;
    if (!validCallSign(s.callSign)) s.callSign = '';
    if (s.grid.isNotEmpty && !_gridPattern.hasMatch(s.grid)) s.grid = '';
    if (s.carrier < 1000 || s.carrier > 3000) s.carrier = 1500;
    s.carrier -= s.carrier % 50;
    if (!noiseChoices.containsKey(s.noiseSymbols)) s.noiseSymbols = 6;
    final m = p.getString('macros');
    if (m != null) {
      try {
        final list = [for (final j in jsonDecode(m) as List) Macro.fromJson(j as Map<String, dynamic>)];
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

  Future<void> save() async {
    final p = await SharedPreferences.getInstance();
    await p.setString('callSign', callSign);
    await p.setString('grid', grid);
    await p.setInt('carrier', carrier);
    await p.setInt('noiseSymbols', noiseSymbols);
    await p.setBool('fancyHeader', fancyHeader);
    await p.setString('macros', jsonEncode([for (final m in macros) m.toJson()]));
  }
}
