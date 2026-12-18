import 'package:flutter_test/flutter_test.dart';
import 'package:material_ui/material_ui.dart';

import 'package:chattergram/fixed_width.dart';

void main() {
  test('fixedWidth keeps the base style and sets a fixed-width font', () {
    final style = fixedWidth(const TextStyle(fontSize: 17, color: Colors.red));
    expect(style.fontFamily, 'monospace');
    expect(style.fontFamilyFallback, contains('Menlo'));
    expect(style.fontSize, 17);
    expect(style.color, Colors.red);
    expect(fixedWidth(null).fontFamily, 'monospace');
  });
}
