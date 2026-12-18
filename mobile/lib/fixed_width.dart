// Fixed-width text for messages and macros, so ASCII art and columns line
// up, as on the desktop (app/appearance.cc, fixed_width_font).

import 'package:material_ui/material_ui.dart';

/// [base] in the system's fixed-width font: "monospace" on Android, Menlo
/// on iOS (which has no "monospace" family).
TextStyle fixedWidth(TextStyle? base) => (base ?? const TextStyle()).copyWith(
  fontFamily: 'monospace',
  fontFamilyFallback: const ['Menlo', 'Courier'],
);
