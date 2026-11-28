// The receive waterfall: the decoder's spectrogram, scrolling.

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

  @override
  void initState() {
    super.initState();
    _sub = widget.engine.spectrogram.listen(_onFrame);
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
    _image?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return ColoredBox(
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
  }
}
