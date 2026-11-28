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
  ('<TIME>', 'Local time, HH:MM'),
  ('<UTC>', 'UTC time, HH:MMZ'),
  ('<DATE>', 'Local date, YYYY-MM-DD'),
  ('<UDATE>', 'UTC date, YYYY-MM-DD'),
  ('<RXMSG>', 'Last received message'),
  ('<CLEAR>', 'Clear the message box first'),
  ('<TX>', 'Transmit right away'),
  ('<PING>', 'Send a ping'),
];

class MacroContext {
  MacroContext({
    this.myCall = '',
    this.myGrid = '',
    this.theirCall = '',
    this.lastMessage = '',
    DateTime? now,
  }) : now = now ?? DateTime.now();

  final String myCall;
  final String myGrid;
  final String theirCall;
  final String lastMessage;
  final DateTime now;
}

class MacroResult {
  String text = '';
  bool transmit = false;
  bool ping = false;
  bool clear = false;
  final List<String> missing = [];
}

String _two(int n) => n.toString().padLeft(2, '0');
String _hm(DateTime t) => '${_two(t.hour)}:${_two(t.minute)}';
String _ymd(DateTime t) =>
    '${t.year.toString().padLeft(4, '0')}-${_two(t.month)}-${_two(t.day)}';

final _tag = RegExp(r'<([A-Za-z]+[0-9]?)>');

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
      'TIME' => _hm(ctx.now),
      'UTC' => '${_hm(utc)}Z',
      'DATE' => _ymd(ctx.now),
      'UDATE' => _ymd(utc),
      'RXMSG' => need(ctx.lastMessage),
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
      _ => null,
    };
    out.write(value ?? m.group(0));
  }
  out.write(text.substring(last));
  r.text = out.toString();
  return r;
}

/// Default macros: ham CQ, reports with grid and 73; for GMRS and FRS
/// ([ham] false) plain-language calls. Same as the desktop app.
List<Macro> defaultMacros({bool ham = true}) => [
  if (ham) ...[
    const Macro('CQ', 'CQ CQ CQ de <MYCALL> <MYCALL> pse k<TX>'),
    const Macro('Answer', '<CALL> de <MYCALL> '),
    const Macro(
      'Report',
      '<CALL> de <MYCALL>: copied you fine at <UTC>, grid <MYGRID4>. ',
    ),
    const Macro('73', '<CALL> de <MYCALL>: thanks, 73!<TX>'),
    const Macro('Ping', '<PING>'),
    const Macro('QRZ?', 'QRZ? de <MYCALL> k<TX>'),
  ] else ...[
    const Macro('Calling', 'Anyone on frequency? This is <MYCALL><TX>'),
    const Macro('Answer', '<CALL>, this is <MYCALL>. '),
    const Macro('Time', '<CALL>, this is <MYCALL>: it is <TIME> here. '),
    const Macro('Thanks', '<CALL>, this is <MYCALL>: thanks, clear.<TX>'),
    const Macro('Ping', '<PING>'),
    const Macro('Again?', '<CALL>, say again please.<TX>'),
  ],
  for (var i = 6; i < macroCount; ++i) const Macro(),
];
