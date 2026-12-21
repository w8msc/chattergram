/*
Owns the audio engine, encoder and decoder; lives on its own thread

The UI talks to it only through queued signals and slots, so none of the
DSP work or audio device handling ever blocks the event loop.
*/

#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

#include "audio_engine.hh"
#include "modem.hh"
#include "ptt.hh"
#include "settings.hh"

namespace chattergram {

class ModemWorker : public QObject {
	Q_OBJECT

public:
	explicit ModemWorker(QObject *parent = nullptr);

	~ModemWorker() override;

public slots:
	// Opens the audio context; call once after moving to the worker thread.
	void start();

	void configureInput(const chattergram::AudioSettings &input);

	void configureOutput(const chattergram::AudioSettings &output);

	// Opens the PTT port now, so a wrong setting shows up before the first
	// transmission.
	void configurePtt(const chattergram::PttSettings &ptt);

	// Empty message transmits a ping.
	void transmit(const QByteArray &message, const QString &call_sign, const chattergram::EncoderSettings &settings);

	void abortTransmission();

	void setSpectrumEnabled(bool enabled, unsigned tint);

	// Records receptions to dir (empty = don't); mode is a Recording.
	void setRecording(const QString &dir, int mode, int max_files, int max_megabytes);

	void refreshDevices();

	void shutdown();

signals:
	void event(const chattergram::Event &event);

	void listening();

	void transmitting(bool active);

	void error(const QString &message);

	void notice(const QString &message);

	// The selected input device is not connected (unplugged, or not back
	// after sleep). The worker keeps checking and sends listening() once it
	// has reopened it.
	void inputMissing(const QString &device);

	void spectrum(const QImage &spectrum, const QImage &spectrogram);

	// The input level about 10 times a second, in dBFS; -120 while muted.
	void inputLevel(float peak_dbfs, float rms_dbfs, bool clipping);

	void devices(const QStringList &inputs, const QStringList &outputs, const QString &backend);

private:
	void pump();

	void openInput();

	// Reopens the input once its device is back, and notices when it stalls.
	void watchInput();

	bool openPtt();

	// Stops playback, releases PTT and starts the receive mute timer.
	void endTransmission();

	void releasePtt();

	AudioEngine audio;
	bool audio_ok = false;
	std::unique_ptr<Decoder> decoder;
	AudioSettings input;
	AudioSettings output;
	PttSettings ptt_settings;
	Ptt ptt;
	QElapsedTimer ptt_timer;
	qint64 ptt_limit_ms = 0;
	std::vector<int16_t> buffer;
	QElapsedTimer mute_timer;
	bool muted = false;
	bool spectrum_enabled = false;
	unsigned spectrum_tint = 0xffffffff;
	uint64_t spectrum_symbols = 0;
	QString capture_dir;
	Recording capture_mode = Recording::Off;
	RecordingLimits capture_limits;

	// Gives the current decoder the recording settings.
	void applyRecording();
	QElapsedTimer level_timer;
	uint64_t reported_overruns = 0;
	bool input_waiting = false;   // selected input device not connected
	uint64_t input_frames = 0;    // captured_frames() at the last check
	QElapsedTimer input_check;    // since the last watchInput() check
	QElapsedTimer input_moved;    // since captured_frames() last grew
	QImage spectrum_image;
	QImage spectrogram_image;
	class QTimer *timer = nullptr;
};

}

Q_DECLARE_METATYPE(chattergram::Event)
Q_DECLARE_METATYPE(chattergram::AudioSettings)
Q_DECLARE_METATYPE(chattergram::EncoderSettings)
Q_DECLARE_METATYPE(chattergram::PttSettings)
