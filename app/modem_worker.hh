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

	// Empty message transmits a ping.
	void transmit(const QByteArray &message, const QString &call_sign, const chattergram::EncoderSettings &settings);

	void abortTransmission();

	void setSpectrumEnabled(bool enabled, unsigned tint);

	void refreshDevices();

	void shutdown();

signals:
	void event(const chattergram::Event &event);

	void listening();

	void transmitting(bool active);

	void error(const QString &message);

	void notice(const QString &message);

	void spectrum(const QImage &spectrum, const QImage &spectrogram);

	void devices(const QStringList &inputs, const QStringList &outputs, const QString &backend);

private:
	void pump();

	void openInput();

	AudioEngine audio;
	bool audio_ok = false;
	std::unique_ptr<Decoder> decoder;
	AudioSettings input;
	AudioSettings output;
	std::vector<int16_t> buffer;
	QElapsedTimer mute_timer;
	bool muted = false;
	bool spectrum_enabled = false;
	unsigned spectrum_tint = 0xffffffff;
	uint64_t spectrum_symbols = 0;
	uint64_t reported_overruns = 0;
	QImage spectrum_image;
	QImage spectrogram_image;
	class QTimer *timer = nullptr;
};

}

Q_DECLARE_METATYPE(chattergram::Event)
Q_DECLARE_METATYPE(chattergram::AudioSettings)
Q_DECLARE_METATYPE(chattergram::EncoderSettings)
