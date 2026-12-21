// The receive waterfall: the decoder's spectrogram, scrolling, with the
// input level meter at its right.

import 'dart:async';
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:material_ui/material_ui.dart';

import 'native.dart';

class Waterfall extends StatefulWidget {
  const Waterfall({super.key, required this.engine});

  final ModemEngine engine;

  @override
  State<Waterfall> createState() => _WaterfallState();
}

class _WaterfallState extends State<Waterfall> {
  StreamSubscription<Uint8List>? _sub;
  ui.Image? _image;
  bool _decoding = false;
  Timer? _levelTimer;
  InputLevel? _level;

  @override
  void initState() {
    super.initState();
    _sub = widget.engine.spectrogram.listen(_onFrame);
    _levelTimer = Timer.periodic(const Duration(milliseconds: 100), (_) {
      final l = widget.engine.inputLevel();
      if (l?.peakDbfs != _level?.peakDbfs ||
          l?.rmsDbfs != _level?.rmsDbfs ||
          l?.clipping != _level?.clipping) {
        setState(() => _level = l);
      }
    });
  }

  void _onFrame(Uint8List pixels) {
    // Drop frames while the previous one is still being converted.
    if (_decoding) return;
    _decoding = true;
    ui.decodeImageFromPixels(
      pixels,
      spectrogramWidth,
      spectrogramHeight,
      ui.PixelFormat.bgra8888,
      (image) {
        _decoding = false;
        if (!mounted) {
          image.dispose();
          return;
        }
        final old = _image;
        setState(() => _image = image);
        old?.dispose();
      },
    );
  }

  @override
  void dispose() {
    _sub?.cancel();
    _levelTimer?.cancel();
    _image?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final waterfall = ColoredBox(
      color: Colors.black,
      child: SizedBox.expand(
        child: _image == null
            ? const Center(
                child: Text(
                  'Listening…',
                  style: TextStyle(color: Colors.white54),
                ),
              )
            : RawImage(
                image: _image,
                fit: BoxFit.fill,
                filterQuality: FilterQuality.medium,
              ),
      ),
    );
    return Row(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Expanded(child: waterfall),
        const SizedBox(width: 3),
        Tooltip(
          message: levelText(_level),
          triggerMode: TooltipTriggerMode.tap,
          child: SizedBox(
            width: 10,
            child: CustomPaint(painter: _LevelPainter(_level)),
          ),
        ),
      ],
    );
  }
}

/// The meter shows -60..0 dBFS; peaks between these decode best.
const double _floor = -60, _goodLow = -30, _goodHigh = -3;

String levelText(InputLevel? l) {
  if (l == null || l.muted) return 'Input level: no input';
  var s =
      'Input level: peak ${l.peakDbfs.toStringAsFixed(1)} dBFS, '
      'average ${l.rmsDbfs.toStringAsFixed(1)} dBFS';
  if (l.clipping) {
    s += '\nClipping: turn the radio\'s volume down';
  } else if (l.peakDbfs < _goodLow) {
    s += '\nQuiet: peaks around -10 dBFS decode best';
  }
  return s;
}

/// The average level as a bar, the peak as a line, red when the input
/// clipped in the last second; the good range marked on the left.
class _LevelPainter extends CustomPainter {
  _LevelPainter(this.level);

  final InputLevel? level;

  static const _red = Color(0xffe53935);

  @override
  void paint(Canvas canvas, Size size) {
    canvas.drawRect(Offset.zero & size, Paint()..color = Colors.black);
    double y(double db) =>
        size.height * (1 - ((db - _floor) / -_floor).clamp(0.0, 1.0));
    canvas.drawRect(
      Rect.fromLTRB(0, y(_goodHigh), 2, y(_goodLow)),
      Paint()..color = const Color(0xff4caf50),
    );
    final l = level;
    if (l == null || l.muted) return;
    final clip = l.clipping;
    if (l.rmsDbfs > _floor) {
      final color = clip
          ? _red
          : l.peakDbfs > _goodHigh
          ? const Color(0xfffdd835)
          : const Color(0xff66bb6a);
      canvas.drawRect(
        Rect.fromLTRB(3, y(l.rmsDbfs), size.width, size.height),
        Paint()..color = color,
      );
    }
    if (l.peakDbfs > _floor) {
      canvas.drawLine(
        Offset(3, y(l.peakDbfs)),
        Offset(size.width, y(l.peakDbfs)),
        Paint()
          ..color = clip ? _red : Colors.white
          ..strokeWidth = 1.5,
      );
    }
    if (clip) {
      canvas.drawRect(
        Rect.fromLTWH(0, 0, size.width, 4),
        Paint()..color = _red,
      );
    }
  }

  @override
  bool shouldRepaint(_LevelPainter old) =>
      old.level?.peakDbfs != level?.peakDbfs ||
      old.level?.rmsDbfs != level?.rmsDbfs ||
      old.level?.clipping != level?.clipping;
}
