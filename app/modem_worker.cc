/*
Owns the audio engine, encoder and decoder; lives on its own thread
*/

#include "modem_worker.hh"

#include <QFile>
#include <QTimer>

namespace chattergram {

namespace {

// Like the Android app, ignore the input while transmitting and for a
// second afterwards so we don't decode our own signal or its echo.
constexpr int kMuteAfterTransmitMs = 1000;

// How often the capture ring buffer is drained.
constexpr int kPumpIntervalMs = 10;

// How often the input device is checked, and how long it may deliver
// nothing before it counts as stalled (unplugged, or not resumed after the
// computer slept) and is reopened.
constexpr int kInputCheckMs = 1000;
constexpr int kInputStallMs = 3000;

// PTT is force-released this long after the audio should have ended, in
// case playback never reports that it finished.
constexpr qint64 kPttGraceMs = 5000;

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
		applyRecording();
	}
	if (changed || rate_changed)
		openInput();
}

void ModemWorker::openInput() {
	if (!audio_ok || !decoder)
		return;
	std::string err, note;
	input_check.start();
	if (!audio.device_present(true, input.device.toStdString())) {
		// Never fall back to another device: keep checking for this one.
		audio.stop_capture();
		if (!input_waiting)
			emit inputMissing(input.device);
		input_waiting = true;
		return;
	}
	if (!audio.start_capture(input.device.toStdString(), input.rate, channel_count(input.channel), err, note)) {
		emit error(QString::fromStdString(err));
		return;
	}
	input_waiting = false;
	input_frames = audio.captured_frames();
	input_moved.start();
	reported_overruns = 0;
	if (!note.empty())
		emit notice(QString::fromStdString(note));
	if (!muted)
		emit listening();
}

void ModemWorker::configureOutput(const AudioSettings &out) {
	output = out;
}

void ModemWorker::configurePtt(const PttSettings &p) {
	ptt_settings = p;
	if (ptt.keyed())
		endTransmission();
	ptt.close();
	if (p.method != PttMethod::None)
		openPtt();
}

bool ModemWorker::openPtt() {
	std::string err;
	if (ptt.open(ptt_settings.method, ptt_settings.port.toStdString(), ptt_settings.gpio, err))
		return true;
	emit error(tr("PTT: %1").arg(QString::fromStdString(err)));
	return false;
}

void ModemWorker::releasePtt() {
	if (!ptt.keyed())
		return;
	std::string err;
	if (!ptt.set(false, err)) {
		// Closing a serial port drops RTS and DTR, which is the best we can do.
		ptt.close();
		emit error(tr("PTT: %1").arg(QString::fromStdString(err)));
	}
}

void ModemWorker::endTransmission() {
	audio.stop_playback();
	releasePtt();
	mute_timer.start();
	emit transmitting(false);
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
	// Never key the radio (or play through the computer's speakers) when
	// the selected output device is gone.
	if (!audio.device_present(false, output.device.toStdString())) {
		emit error(tr("Not transmitting: output device \"%1\" is not connected").arg(output.device));
		emit transmitting(false);
		return;
	}
	bool use_ptt = ptt_settings.method != PttMethod::None;
	std::string err, note;
	if (use_ptt) {
		// Reopen if the interface was unplugged and plugged back in, or failed before.
		if (!ptt.is_open() && !openPtt()) {
			emit transmitting(false);
			return;
		}
		int ch = channel_count(output.channel);
		add_ptt_padding(samples, output.rate, ch, ptt_settings.lead_ms, ptt_settings.tail_ms);
		ptt_limit_ms = qint64(samples.size() / ch) * 1000 / output.rate + kPttGraceMs;
		if (!ptt.set(true, err)) {
			// One retry with a fresh handle covers a replugged interface.
			err.clear();
			bool reopened = openPtt();  // reports its own failure
			if (!reopened || !ptt.set(true, err)) {
				if (reopened)
					emit error(tr("PTT: %1").arg(QString::fromStdString(err)));
				emit transmitting(false);
				return;
			}
		}
		ptt_timer.start();
	}
	if (!audio.play(std::move(samples), output.device.toStdString(), output.rate, channel_count(output.channel), err, note)) {
		releasePtt();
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
	if (!audio.playing()) {
		releasePtt();
		return;
	}
	endTransmission();
}

void ModemWorker::setSpectrumEnabled(bool enabled, unsigned tint) {
	spectrum_enabled = enabled;
	spectrum_tint = tint;
}

void ModemWorker::setRecording(const QString &dir, int mode, int max_files, int max_megabytes) {
	capture_dir = dir;
	capture_mode = static_cast<Recording>(mode);
	capture_limits = {max_files, max_megabytes};
	applyRecording();
}

void ModemWorker::applyRecording() {
	if (decoder)
		decoder->set_recording(QFile::encodeName(capture_dir).toStdString(), capture_mode, capture_limits);
}

void ModemWorker::shutdown() {
	if (timer)
		timer->stop();
	audio.stop_playback();
	ptt.close();
	audio.stop_capture();
}

void ModemWorker::watchInput() {
	if (!audio_ok || (input_check.isValid() && input_check.elapsed() < kInputCheckMs))
		return;
	input_check.start();
	if (input_waiting) {
		openInput();
		return;
	}
	if (!audio.capturing() || !input_moved.isValid())
		return;
	uint64_t frames = audio.captured_frames();
	if (frames != input_frames) {
		input_frames = frames;
		input_moved.start();
	} else if (input_moved.elapsed() > kInputStallMs) {
		// Unplugged, or not resumed after sleep: start over with the same
		// device, or wait for it to come back.
		audio.stop_capture();
		bool back = audio.device_present(true, input.device.toStdString());
		openInput();
		if (back && audio.capturing())
			emit notice(tr("Audio input stopped delivering sound; reopened it"));
	}
}

void ModemWorker::pump() {
	if (audio.playing() && audio.playback_finished()) {
		endTransmission();
	} else if (ptt.keyed() && ptt_timer.elapsed() > ptt_limit_ms) {
		bool was_playing = audio.playing();
		audio.stop_playback();
		releasePtt();
		emit error(tr("PTT released: transmission took longer than expected"));
		if (was_playing) {
			mute_timer.start();
			emit transmitting(false);
		}
	}
	if (muted && mute_timer.isValid() && mute_timer.elapsed() >= kMuteAfterTransmitMs) {
		muted = false;
		audio.drain_capture();
		if (decoder) {
			// Start from a clean state so a half-heard echo can't linger.
			decoder = Decoder::create(input.rate);
			applyRecording();
			spectrum_symbols = 0;
		}
		emit listening();
	}
	if (!decoder)
		return;
	watchInput();

	uint64_t overruns = audio.capture_overruns();
	if (overruns != reported_overruns) {
		reported_overruns = overruns;
		emit notice(tr("Audio input overrun, %1 frames dropped").arg(overruns));
	}

	if (!level_timer.isValid() || level_timer.elapsed() >= 100) {
		level_timer.start();
		if (muted) {
			emit inputLevel(-120, -120, false);
		} else {
			InputLevel l = decoder->input_level();
			emit inputLevel(l.peak_dbfs, l.rms_dbfs, l.clipping);
		}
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
