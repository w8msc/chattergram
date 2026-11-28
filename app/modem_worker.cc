/*
Owns the audio engine, encoder and decoder; lives on its own thread
*/

#include "modem_worker.hh"

#include <QTimer>

namespace chattergram {

namespace {

// Like the Android app, ignore the input while transmitting and for a
// second afterwards so we don't decode our own signal or its echo.
constexpr int kMuteAfterTransmitMs = 1000;

// How often the capture ring buffer is drained.
constexpr int kPumpIntervalMs = 10;

}

ModemWorker::ModemWorker(QObject *parent) : QObject(parent) {}

ModemWorker::~ModemWorker() = default;

void ModemWorker::start() {
	std::string err;
	audio_ok = audio.init(err);
	if (!audio_ok) {
		emit error(QString::fromStdString(err));
		return;
	}
	timer = new QTimer(this);
	timer->setTimerType(Qt::PreciseTimer);
	connect(timer, &QTimer::timeout, this, &ModemWorker::pump);
	timer->start(kPumpIntervalMs);
	spectrum_image = QImage(kSpectrumWidth, kSpectrumHeight, QImage::Format_ARGB32_Premultiplied);
	spectrogram_image = QImage(kSpectrogramWidth, kSpectrogramHeight, QImage::Format_ARGB32_Premultiplied);
	spectrum_image.fill(0);
	spectrogram_image.fill(0);
	refreshDevices();
}

void ModemWorker::refreshDevices() {
	if (!audio_ok)
		return;
	QStringList in, out;
	for (const auto &d : audio.capture_devices())
		in << QString::fromStdString(d.name);
	for (const auto &d : audio.playback_devices())
		out << QString::fromStdString(d.name);
	emit devices(in, out, QString::fromStdString(audio.backend()));
}

void ModemWorker::configureInput(const AudioSettings &in) {
	bool rate_changed = !decoder || decoder->rate() != in.rate;
	bool changed = in != input || !audio.capturing();
	input = in;
	if (rate_changed) {
		decoder = Decoder::create(input.rate);
		if (!decoder) {
			emit error(tr("Cannot create decoder at %1 Hz").arg(input.rate));
			return;
		}
	}
	if (changed || rate_changed)
		openInput();
}

void ModemWorker::openInput() {
	if (!audio_ok || !decoder)
		return;
	std::string err, note;
	if (!audio.start_capture(input.device.toStdString(), input.rate, channel_count(input.channel), err, note)) {
		emit error(QString::fromStdString(err));
		return;
	}
	reported_overruns = 0;
	if (!note.empty())
		emit notice(QString::fromStdString(note));
	if (!muted)
		emit listening();
}

void ModemWorker::configureOutput(const AudioSettings &out) {
	output = out;
}

void ModemWorker::transmit(const QByteArray &message, const QString &call_sign, const EncoderSettings &settings) {
	// Every transmit() is answered with transmitting(false) eventually, even
	// on failure, so the UI's queue never stalls.
	if (!audio_ok) {
		emit transmitting(false);
		return;
	}
	std::vector<int16_t> samples = encode(output.rate, std::string_view(message.constData(), message.size()),
		call_sign.toStdString(), settings, output.channel);
	if (samples.empty()) {
		emit error(tr("Cannot encode message"));
		emit transmitting(false);
		return;
	}
	std::string err, note;
	if (!audio.play(std::move(samples), output.device.toStdString(), output.rate, channel_count(output.channel), err, note)) {
		emit error(QString::fromStdString(err));
		emit transmitting(false);
		return;
	}
	if (!note.empty())
		emit notice(QString::fromStdString(note));
	muted = true;
	mute_timer.invalidate();
	emit transmitting(true);
}

void ModemWorker::abortTransmission() {
	if (!audio.playing())
		return;
	audio.stop_playback();
	mute_timer.start();
	emit transmitting(false);
}

void ModemWorker::setSpectrumEnabled(bool enabled, unsigned tint) {
	spectrum_enabled = enabled;
	spectrum_tint = tint;
}

void ModemWorker::shutdown() {
	if (timer)
		timer->stop();
	audio.stop_playback();
	audio.stop_capture();
}

void ModemWorker::pump() {
	if (audio.playing() && audio.playback_finished()) {
		audio.stop_playback();
		mute_timer.start();
		emit transmitting(false);
	}
	if (muted && mute_timer.isValid() && mute_timer.elapsed() >= kMuteAfterTransmitMs) {
		muted = false;
		audio.drain_capture();
		if (decoder) {
			// Start from a clean state so a half-heard echo can't linger.
			decoder = Decoder::create(input.rate);
			spectrum_symbols = 0;
		}
		emit listening();
	}
	if (!decoder)
		return;

	uint64_t overruns = audio.capture_overruns();
	if (overruns != reported_overruns) {
		reported_overruns = overruns;
		emit notice(tr("Audio input overrun, %1 frames dropped").arg(overruns));
	}

	int ch = channel_count(input.channel);
	size_t chunk = frames_per_symbol(input.rate);
	buffer.resize(chunk * ch);
	for (;;) {
		size_t n = audio.read_capture(buffer.data(), chunk);
		if (n == 0)
			break;
		if (muted)
			continue;
		decoder->feed(buffer.data(), n, input.channel, [this](const Event &e) { emit event(e); });
		if (spectrum_enabled && decoder->symbols() != spectrum_symbols) {
			spectrum_symbols = decoder->symbols();
			if (decoder->spectrum(reinterpret_cast<uint32_t *>(spectrum_image.bits()),
					reinterpret_cast<uint32_t *>(spectrogram_image.bits()), spectrum_tint))
				emit spectrum(spectrum_image.copy(), spectrogram_image.copy());
		}
	}
}

}
