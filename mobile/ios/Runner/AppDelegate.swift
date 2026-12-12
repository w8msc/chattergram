import AVFoundation
import Flutter
import UIKit

@main
@objc class AppDelegate: FlutterAppDelegate, FlutterImplicitEngineDelegate {
  override func application(
    _ application: UIApplication,
    didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
  ) -> Bool {
    configureAudioSession()
    return super.application(application, didFinishLaunchingWithOptions: launchOptions)
  }

  func didInitializeImplicitFlutterEngine(_ engineBridge: FlutterImplicitEngineBridge) {
    GeneratedPluginRegistrant.register(with: engineBridge.pluginRegistry)
  }

  /// Play and record in measurement mode: iOS then leaves out the voice
  /// processing (echo cancelling, noise suppression, automatic gain) that
  /// would mangle the OFDM symbols, like Android's "unprocessed" input.
  /// The native audio (miniaudio) is told not to change the category.
  /// Output goes to the speaker, not the earpiece, unless a headset or
  /// cable is plugged in.
  private func configureAudioSession() {
    let session = AVAudioSession.sharedInstance()
    do {
      try session.setCategory(.playAndRecord, mode: .measurement, options: [.defaultToSpeaker])
      try session.setActive(true)
    } catch {
      NSLog("ChatterGram: audio session setup failed: \(error)")
    }
  }
}
