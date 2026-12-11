import 'package:flutter/foundation.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:chattergram/licenses.dart';

void main() {
  test('View licenses lists ChatterGram, Rattlegram and miniaudio', () async {
    registerLicenses();
    final entries = await LicenseRegistry.licenses.toList();
    final packages = entries.expand((e) => e.packages).toSet();
    expect(packages, containsAll(['ChatterGram', 'Rattlegram', 'miniaudio']));
    final rattlegram = entries.firstWhere(
      (e) => e.packages.contains('Rattlegram'),
    );
    final text = rattlegram.paragraphs.map((p) => p.text).join(' ');
    expect(text, contains('Ahmet Inan'));
  });
}
