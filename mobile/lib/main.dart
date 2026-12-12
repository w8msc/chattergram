// ChatterGram for Android and iOS: text messages over audio, Rattlegram compatible.

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:permission_handler/permission_handler.dart';

import 'app_state.dart';
import 'chat_screen.dart';
import 'licenses.dart';
import 'native.dart';
import 'notice_screen.dart';
import 'settings.dart';

export 'version.dart';

// Teal and amber from the app icon.
const _seed = Color(0xFF125E6E);

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  registerLicenses();
  final settings = await Settings.load();
  final state = AppState(settings, ModemEngine());
  if (const bool.fromEnvironment('CHATTERGRAM_DEMO')) state.loadDemo();
  runApp(ChatterGramApp(state: state));
}

class ChatterGramApp extends StatelessWidget {
  const ChatterGramApp({super.key, required this.state});

  final AppState state;

  @override
  Widget build(BuildContext context) {
    return ValueListenableBuilder<Appearance>(
      valueListenable: state.appearance,
      builder: (context, appearance, _) => MaterialApp(
        title: 'ChatterGram',
        debugShowCheckedModeBanner: false,
        theme: ThemeData(colorSchemeSeed: _seed, brightness: Brightness.light),
        darkTheme: ThemeData(
          colorSchemeSeed: _seed,
          brightness: Brightness.dark,
        ),
        themeMode: switch (appearance) {
          Appearance.system => ThemeMode.system,
          Appearance.light => ThemeMode.light,
          Appearance.dark => ThemeMode.dark,
        },
        builder: (context, child) => ClearOfSystemBars(child: child!),
        home: _Startup(state: state),
      ),
    );
  }
}

/// Asks the operator to accept responsibility (once per notice version),
/// then for the microphone, then starts the modem.
class _Startup extends StatefulWidget {
  const _Startup({required this.state});

  final AppState state;

  @override
  State<_Startup> createState() => _StartupState();
}

class _StartupState extends State<_Startup> with WidgetsBindingObserver {
  PermissionStatus? _mic;
  bool _started = false;
  bool _declined = false; // iOS only: apps there can't quit themselves
  late final OperatorNotice _notice = widget.state.engine.operatorNotice;
  late bool _noticeAccepted =
      widget.state.settings.noticeAccepted >= _notice.version;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    if (_noticeAccepted) _requestMic();
  }

  Future<void> _acceptNotice() async {
    await widget.state.settings.acceptNotice(_notice.version);
    if (!mounted) return;
    setState(() => _noticeAccepted = true);
    _requestMic();
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState s) {
    // Coming back from the system settings after granting access there.
    if (s == AppLifecycleState.resumed && !_started && _noticeAccepted) {
      _requestMic();
    }
    // The screen is going away (Back): release the microphone. The process
    // may live on; the next start replaces the engine anyway.
    if (s == AppLifecycleState.detached && _started) {
      widget.state.stopEngine();
      _started = false;
    }
  }

  Future<void> _requestMic() async {
    final status = await Permission.microphone.request();
    if (!mounted) return;
    setState(() => _mic = status);
    if (status.isGranted && !_started) {
      _started = await widget.state.startEngine();
      if (!mounted) return;
      if (!_started) widget.state.setStatus('Cannot start the modem');
    }
  }

  @override
  Widget build(BuildContext context) {
    if (_declined) return const _DeclinedScreen();
    if (!_noticeAccepted) {
      // Declining quits; nothing is saved, so it is asked again next time.
      // iOS apps may not quit themselves: everything stays locked instead.
      return NoticeScreen(
        notice: _notice,
        onAccept: _acceptNotice,
        onDecline: defaultTargetPlatform == TargetPlatform.iOS
            ? () => setState(() => _declined = true)
            : SystemNavigator.pop,
      );
    }
    final mic = _mic;
    if (mic == null) {
      return const Scaffold(body: Center(child: CircularProgressIndicator()));
    }
    if (!mic.isGranted) {
      return Scaffold(
        body: SafeArea(
          child: Padding(
            padding: const EdgeInsets.all(32),
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              children: [
                const Icon(Icons.mic_off, size: 64),
                const SizedBox(height: 16),
                Text(
                  'Microphone access needed',
                  style: Theme.of(context).textTheme.headlineSmall,
                ),
                const SizedBox(height: 12),
                const Text(
                  'ChatterGram decodes messages from the microphone. Audio is processed on this phone and never leaves it.',
                  textAlign: TextAlign.center,
                ),
                const SizedBox(height: 24),
                FilledButton(
                  onPressed: mic.isPermanentlyDenied
                      ? openAppSettings
                      : _requestMic,
                  child: Text(
                    mic.isPermanentlyDenied
                        ? 'Open app settings'
                        : 'Allow microphone',
                  ),
                ),
              ],
            ),
          ),
        ),
      );
    }
    return ChatScreen(state: widget.state);
  }
}

/// Keeps every screen, sheet and dialog clear of the phone's navigation bar
/// (gesture bar or the three buttons, at the bottom or, in landscape, at a
/// side). Android 15 draws apps edge to edge, so without this the bar covers
/// the bottom of lists and the buttons of bottom sheets. The status bar at
/// the top is left to the app bars, which already keep clear of it.
class ClearOfSystemBars extends StatelessWidget {
  const ClearOfSystemBars({super.key, required this.child});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final mq = MediaQuery.of(context);
    final bars = mq.viewPadding;
    EdgeInsets clear(EdgeInsets e) =>
        EdgeInsets.fromLTRB(0, e.top, 0, 0); // only the status bar stays
    return ColoredBox(
      color: Theme.of(context).colorScheme.surface,
      child: Padding(
        padding: EdgeInsets.only(
          left: bars.left,
          right: bars.right,
          bottom: bars.bottom,
        ),
        child: MediaQuery(
          data: mq.copyWith(
            padding: clear(mq.padding),
            viewPadding: clear(mq.viewPadding),
            // The keyboard is measured from the screen's bottom edge; the
            // part over the navigation bar is already taken care of.
            viewInsets: mq.viewInsets.copyWith(
              bottom: (mq.viewInsets.bottom - bars.bottom).clamp(
                0.0,
                double.infinity,
              ),
            ),
          ),
          child: child,
        ),
      ),
    );
  }
}

/// iOS, after the operator notice was declined: nothing but how to close.
class _DeclinedScreen extends StatelessWidget {
  const _DeclinedScreen();

  @override
  Widget build(BuildContext context) {
    return const Scaffold(
      body: SafeArea(
        child: Center(
          child: Padding(
            padding: EdgeInsets.all(24),
            child: Text(
              'ChatterGram can only be used after accepting the operator '
              'notice.\n\nTo close it, swipe up from the bottom of the screen '
              'and pause, then swipe ChatterGram away. The notice is shown '
              'again the next time it starts.',
              textAlign: TextAlign.center,
            ),
          ),
        ),
      ),
    );
  }
}
