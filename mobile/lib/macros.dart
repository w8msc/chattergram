// Macros, as in the desktop app (app/macros.cc).
//
// A macro is a label and a text with tags in angle brackets. Text tags are
// replaced when the macro runs; action tags control what happens afterwards.
// Unknown tags are left as typed.

const int macroCount = 12;

class Macro {
  const Macro([this.label = '', this.text = '']);

  final String label;
  final String text;

  bool get isEmpty => text.trim().isEmpty;

  Map<String, String> toJson() => {'label': label, 'text': text};

  factory Macro.fromJson(Map<String, dynamic> j) =>
      Macro(j['label'] as String? ?? '', j['text'] as String? ?? '');
}

const macroTags = <(String, String)>[
  ('<MYCALL>', 'Your call sign'),
  ('<CALL>', "Other station's call sign"),
  ('<MYGRID>', 'Your grid square, e.g. FN31pr'),
  ('<MYGRID4>', 'Your grid square, first 4 characters'),
  ('<TIME>', 'UTC time, HH:MM'),
  ('<UTC>', 'UTC time, HH:MMZ'),
  ('<DATE>', 'UTC date, YYYY-MM-DD (same as <UDATE>)'),
  ('<UDATE>', 'UTC date, YYYY-MM-DD'),
  ('<RXMSG>', 'Last received message'),
  ('<GPS>', 'Your position from the GPS as an NMEA 0183 GGA sentence'),
  ('<CLEAR>', 'Clear the message box first'),
  ('<TX>', 'Transmit right away'),
  ('<PING>', 'Send a ping'),
  ('<RESET_QSO>', 'Clear the QSO: call, grid, comment, date and times'),
];

class MacroContext {
  MacroContext({
    this.myCall = '',
    this.myGrid = '',
    this.theirCall = '',
    this.lastMessage = '',
    this.gps = '',
    DateTime? now,
  }) : now = now ?? DateTime.now();

  final String myCall;
  final String myGrid;
  final String theirCall;
  final String lastMessage;
  final String gps; // GGA sentence of the current position, empty if none
  final DateTime now;
}

class MacroResult {
  String text = '';
  bool transmit = false;
  bool ping = false;
  bool clear = false;
  bool resetQso = false; // clear the QSO (after the text is expanded)
  final List<String> missing = [];
}

String _two(int n) => n.toString().padLeft(2, '0');
String _hm(DateTime t) => '${_two(t.hour)}:${_two(t.minute)}';
String _ymd(DateTime t) =>
    '${t.year.toString().padLeft(4, '0')}-${_two(t.month)}-${_two(t.day)}';

final _tag = RegExp(r'<([A-Za-z]+(?:_[A-Za-z]+)*[0-9]?)>');

/// True if the macro text uses `<GPS>` (in any case): the phone's location is
/// only used while some macro does.
bool usesGpsTag(String text) => text.toUpperCase().contains('<GPS>');

MacroResult expandMacro(String text, MacroContext ctx) {
  final r = MacroResult();
  final out = StringBuffer();
  var last = 0;
  for (final m in _tag.allMatches(text)) {
    out.write(text.substring(last, m.start));
    last = m.end;
    final name = m.group(1)!.toUpperCase();
    String need(String v) {
      if (v.isEmpty) r.missing.add(name);
      return v;
    }

    final utc = ctx.now.toUtc();
    final String? value = switch (name) {
      'MYCALL' => need(ctx.myCall),
      'CALL' => need(ctx.theirCall),
      'MYGRID' => need(ctx.myGrid),
      'MYGRID4' => need(
        ctx.myGrid.length > 4 ? ctx.myGrid.substring(0, 4) : ctx.myGrid,
      ),
      'TIME' => _hm(utc), // always UTC, like every time in the app
      'UTC' => '${_hm(utc)}Z',
      'DATE' => _ymd(utc),
      'UDATE' => _ymd(utc),
      'RXMSG' => need(ctx.lastMessage),
      'GPS' => need(ctx.gps),
      'TX' => () {
        r.transmit = true;
        return '';
      }(),
      'PING' => () {
        r.ping = true;
        return '';
      }(),
      'CLEAR' => () {
        r.clear = true;
        return '';
      }(),
      'RESET_QSO' => () {
        r.resetQso = true;
        return '';
      }(),
      _ => null,
    };
    out.write(value ?? m.group(0));
  }
  out.write(text.substring(last));
  r.text = out.toString();
  return r;
}

List<Macro> defaultMacros() => [
  const Macro('CQ', 'CQ CQ CQ de <MYCALL> <MYCALL> pse k<TX>'),
  const Macro('Answer', '<CALL> de <MYCALL> '),
  const Macro(
    'Report',
    '<CALL> de <MYCALL>: copied you fine at <UTC>, grid <MYGRID4>. ',
  ),
  const Macro('73', '<CALL> de <MYCALL>: thanks, 73!<TX>'),
  const Macro('Ping', '<PING>'),
  const Macro('QRZ?', 'QRZ? de <MYCALL> k<TX>'),
  for (var i = 6; i < macroCount; ++i) const Macro(),
];
