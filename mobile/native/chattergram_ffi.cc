/*
C interface to the ChatterGram modem and audio for the Flutter app

Mirrors app/modem_worker.cc: one worker thread owns the audio engine
(which is not thread-safe) and the decoder, and talks to the caller only
through locked queues.
*/

#include "chattergram_ffi.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "adif.hh"
#include "audio_engine.hh"
#include "band_plans.hh"
#include "call_alert.hh"
#include "demo.hh"
#include "modem.hh"
#include "nmea.hh"
#include "operator_notice.hh"

using namespace chattergram;

namespace {

// Ignore the input while transmitting and for a second afterwards so we
// don't decode our own signal or its echo.
constexpr auto kMuteAfterTransmit = std::chrono::milliseconds(1000);
constexpr auto kPumpInterval = std::chrono::milliseconds(10);

struct Command {
	enum class Kind { Transmit, Abort } kind;
	std::string payload;
	std::string call_sign;
	EncoderSettings settings;
};

struct RecordingSettings {
	std::string dir;
	Recording mode = Recording::Off;
	RecordingLimits limits;
};

void copy_text(char *dst, size_t size, std::string_view src) {
	size_t n = std::min(src.size(), size - 1);
	std::memcpy(dst, src.data(), n);
	dst[n] = 0;
}

class Engine {
public:
	Engine(int rate, std::string input, std::string output)
		: rate(rate), input_device(std::move(input)), output_device(std::move(output)) {
		spectrum.assign(kSpectrumWidth * kSpectrumHeight, 0);
		spectrogram.assign(kSpectrogramWidth * kSpectrogramHeight, 0);
		shared_spectrogram = spectrogram;
		thread = std::thread([this] { run(); });
	}

	~Engine() {
		running = false;
		thread.join();
	}

	void post(Command c) {
		std::lock_guard<std::mutex> lock(mutex);
		commands.push_back(std::move(c));
	}

	bool poll(cg_event &out) {
		std::lock_guard<std::mutex> lock(mutex);
		if (events.empty())
			return false;
		out = events.front();
		events.pop_front();
		return true;
	}

	int input_level(float &peak, float &rms) const {
		peak = level_peak;
		rms = level_rms;
		return level_clipping ? 1 : 0;
	}

	void set_recording(const RecordingSettings &r) {
		std::lock_guard<std::mutex> lock(mutex);
		recording = r;
		capture_changed = true;
	}

	bool copy_spectrogram(uint32_t *pixels, uint64_t &serial) {
		std::lock_guard<std::mutex> lock(mutex);
		if (serial == spectrogram_serial)
			return false;
		std::copy(shared_spectrogram.begin(), shared_spectrogram.end(), pixels);
		serial = spectrogram_serial;
		return true;
	}

private:
	void emit(cg_event e) {
		std::lock_guard<std::mutex> lock(mutex);
		// A UI that stops polling must not make us grow without bound.
		if (events.size() < 1000)
			events.push_back(e);
	}

	void status(int type, std::string_view text = {}) {
		cg_event e{};
		e.type = type;
		e.payload_len = int32_t(std::min(text.size(), sizeof e.payload - 1));
		copy_text(e.payload, sizeof e.payload, text);
		emit(e);
	}

	void decoded(const Event &ev) {
		cg_event e{};
		e.type = static_cast<int32_t>(ev.type);
		e.mode = ev.mode;
		e.flipped_bits = ev.flipped_bits;
		e.cfo = ev.cfo;
		copy_text(e.call_sign, sizeof e.call_sign, ev.call_sign);
		e.payload_len = int32_t(std::min(ev.payload.size(), sizeof e.payload - 1));
		copy_text(e.payload, sizeof e.payload, ev.payload);
		copy_text(e.summary, sizeof e.summary, diagnosis_summary(ev));
		std::string hints;
		for (const auto &h : diagnosis_hints(ev))
			hints += (hints.empty() ? "" : "\n") + h;
		copy_text(e.hints, sizeof e.hints, hints);
		e.failed = ev.failed ? 1 : 0;
		emit(e);
	}

	void run() {
		std::string err, note;
		if (!audio.init(err)) {
			status(CG_ERROR, err);
			return;
		}
		decoder = Decoder::create(rate);
		apply_capture_dir(true);
		if (!audio.start_capture(input_device, rate, 1, err, note)) {
			status(CG_ERROR, err);
		} else {
			if (!note.empty())
				status(CG_NOTICE, note);
			status(CG_LISTENING);
		}
		std::vector<int16_t> buffer(frames_per_symbol(rate));
		auto next = std::chrono::steady_clock::now();
		while (running) {
			next += kPumpInterval;
			handle_commands();
			pump(buffer);
			std::this_thread::sleep_until(next);
			// Don't try to catch up after the process was suspended.
			if (std::chrono::steady_clock::now() > next + 10 * kPumpInterval)
				next = std::chrono::steady_clock::now();
		}
		audio.stop_playback();
		audio.stop_capture();
	}

	void handle_commands() {
		std::deque<Command> todo;
		{
			std::lock_guard<std::mutex> lock(mutex);
			todo.swap(commands);
		}
		for (Command &c : todo) {
			if (c.kind == Command::Kind::Abort) {
				if (audio.playing())
					end_transmission();
				continue;
			}
			std::vector<int16_t> samples = encode(rate, c.payload, c.call_sign, c.settings, Channel::Mono);
			std::string err, note;
			if (samples.empty()) {
				status(CG_ERROR, "Cannot encode message");
				status(CG_TX_ENDED);
				continue;
			}
			if (audio.playing())
				audio.stop_playback();
			if (!audio.play(std::move(samples), output_device, rate, 1, err, note)) {
				status(CG_ERROR, err);
				status(CG_TX_ENDED);
				continue;
			}
			if (!note.empty())
				status(CG_NOTICE, note);
			muted = true;
			mute_pending = false;
			status(CG_TX_STARTED);
		}
	}

	void end_transmission() {
		audio.stop_playback();
		mute_pending = true;
		mute_since = std::chrono::steady_clock::now();
		status(CG_TX_ENDED);
	}

	void pump(std::vector<int16_t> &buffer) {
		if (audio.playing() && audio.playback_finished())
			end_transmission();
		if (muted && mute_pending && std::chrono::steady_clock::now() - mute_since >= kMuteAfterTransmit) {
			muted = false;
			mute_pending = false;
			audio.drain_capture();
			// Start from a clean state so a half-heard echo can't linger.
			decoder = Decoder::create(rate);
			apply_capture_dir(true);
			spectrum_symbols = 0;
			status(CG_LISTENING);
		}
		if (!decoder)
			return;
		apply_capture_dir(false);
		for (;;) {
			size_t n = audio.read_capture(buffer.data(), buffer.size());
			if (n == 0)
				break;
			if (muted)
				continue;
			decoder->feed(buffer.data(), n, Channel::Mono, [this](const Event &e) { decoded(e); });
			if (decoder->symbols() != spectrum_symbols) {
				spectrum_symbols = decoder->symbols();
				if (decoder->spectrum(spectrum.data(), spectrogram.data())) {
					std::lock_guard<std::mutex> lock(mutex);
					shared_spectrogram = spectrogram;
					++spectrogram_serial;
				}
			}
		}
		if (muted) {
			level_peak = -120;
			level_rms = -120;
			level_clipping = false;
		} else {
			InputLevel l = decoder->input_level();
			level_peak = l.peak_dbfs;
			level_rms = l.rms_dbfs;
			level_clipping = l.clipping;
		}
	}

	// Gives the decoder the recordings folder: a new decoder always, the
	// current one when the folder changed.
	void apply_capture_dir(bool fresh) {
		RecordingSettings r;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (!fresh && !capture_changed)
				return;
			capture_changed = false;
			r = recording;
		}
		if (decoder)
			decoder->set_recording(r.dir, r.mode, r.limits);
	}

	const int rate;
	// Audio devices as AudioEngine names them; empty = the system's choice.
	const std::string input_device, output_device;
	std::atomic<bool> running{true};
	std::thread thread;

	// Worker thread only.
	AudioEngine audio;
	std::unique_ptr<Decoder> decoder;
	bool muted = false, mute_pending = false;
	std::chrono::steady_clock::time_point mute_since;
	uint64_t spectrum_symbols = 0;
	std::vector<uint32_t> spectrum, spectrogram;

	// Shared: atomics, or under mutex.
	std::atomic<float> level_peak{-120}, level_rms{-120};
	std::atomic<bool> level_clipping{false};
	std::mutex mutex;
	RecordingSettings recording;
	bool capture_changed = false;
	std::deque<Command> commands;
	std::deque<cg_event> events;
	std::vector<uint32_t> shared_spectrogram;
	uint64_t spectrogram_serial = 0;
};

std::mutex engine_mutex;
Engine *engine = nullptr;
RecordingSettings recording;  // under engine_mutex, for engines started later

}

extern "C" {

int32_t cg_start(int32_t rate) {
	return cg_start_devices(rate, "", "");
}

int32_t cg_start_devices(int32_t rate, const char *input_device, const char *output_device) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	if (!rate_supported(rate))
		return -1;
	// On Android the process outlives the app's screen: after Back and
	// reopening, a new Dart isolate starts while the old engine still runs.
	// Replace it so the microphone is reopened for the new one.
	delete engine;
	engine = new Engine(rate, input_device ? input_device : "", output_device ? output_device : "");
	engine->set_recording(recording);
	return 0;
}

int32_t cg_input_level(float *peak_dbfs, float *rms_dbfs) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	if (!engine || !peak_dbfs || !rms_dbfs)
		return -1;
	return engine->input_level(*peak_dbfs, *rms_dbfs);
}

void cg_set_recording(const char *dir, int32_t mode, int32_t max_files, int32_t max_megabytes) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	recording.dir = dir ? dir : "";
	recording.mode = mode == CG_RECORD_ALL ? Recording::All : mode == CG_RECORD_FAILED ? Recording::Failed : Recording::Off;
	recording.limits = {max_files, max_megabytes};
	if (engine)
		engine->set_recording(recording);
}

void cg_stop(void) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	delete engine;
	engine = nullptr;
}

int32_t cg_transmit(const uint8_t *payload, int32_t len, const char *call_sign,
		int32_t carrier_frequency, int32_t noise_symbols, int32_t fancy_header) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	if (!engine || len < 0 || len > kPayloadMax || !call_sign || !validate_call_sign(call_sign).empty())
		return -1;
	Command c{Command::Kind::Transmit, std::string(reinterpret_cast<const char *>(payload), len), call_sign, {}};
	c.settings.carrier_frequency = carrier_frequency;
	c.settings.noise_symbols = noise_symbols;
	c.settings.fancy_header = fancy_header != 0;
	engine->post(std::move(c));
	return 0;
}

void cg_abort(void) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	if (engine)
		engine->post(Command{Command::Kind::Abort, {}, {}, {}});
}

int32_t cg_poll(cg_event *out) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	return engine && out && engine->poll(*out) ? 1 : 0;
}

int32_t cg_spectrogram(uint32_t *pixels, uint64_t *serial) {
	std::lock_guard<std::mutex> lock(engine_mutex);
	return engine && pixels && serial && engine->copy_spectrogram(pixels, *serial) ? 1 : 0;
}

int32_t cg_split(const uint8_t *text, int32_t len, int32_t *starts, int32_t *lengths, int32_t max) {
	if (!text || len <= 0)
		return 0;
	std::string_view all(reinterpret_cast<const char *>(text), len);
	std::vector<std::string> parts = split_payload(all);
	// split_payload drops separators, so locate each piece in order.
	size_t from = 0;
	int32_t n = 0;
	for (const std::string &p : parts) {
		size_t at = all.find(p, from);
		if (at == std::string_view::npos)
			at = from;
		if (n < max && starts && lengths) {
			starts[n] = int32_t(at);
			lengths[n] = int32_t(p.size());
		}
		from = at + p.size();
		++n;
	}
	return n;
}

int32_t cg_adif_append(const char *path, const char *call, const char *station_callsign,
		int64_t time_on, int64_t time_off, const char *band, double freq_mhz, const char *my_gridsquare,
		const char *gridsquare, const char *rst_sent, const char *rst_rcvd, const char *comment,
		const char *program_version, char *error, int32_t error_size) {
	auto str = [](const char *s) { return std::string(s ? s : ""); };
	AdifRecord r;
	r.call = str(call);
	r.station_callsign = str(station_callsign);
	r.time = static_cast<std::time_t>(time_on);
	r.time_off = static_cast<std::time_t>(time_off);
	r.band = str(band);
	r.freq_mhz = freq_mhz;
	r.my_gridsquare = str(my_gridsquare);
	r.gridsquare = str(gridsquare);
	r.rst_sent = str(rst_sent);
	r.rst_rcvd = str(rst_rcvd);
	r.comment = str(comment);
	std::string err;
	if (!path || r.call.empty())
		err = "no file or call sign";
	else if (adif_append(path, r, str(program_version), err))
		return 0;
	if (error && error_size > 0)
		copy_text(error, size_t(error_size), err);
	return -1;
}

int32_t cg_band_presets(int32_t plan, cg_preset *out, int32_t max) {
	int32_t n = 0;
	for (const BandPresets &b : band_plan(plan == CG_PLAN_IARU_R1 ? BandPlan::IARU_R1 : BandPlan::US)) {
		for (const auto *list : {&b.fm, &b.usb}) {
			for (const FrequencyPreset &p : *list) {
				if (out && n < max) {
					out[n] = cg_preset{};
					copy_text(out[n].band, sizeof out[n].band, b.band);
					out[n].mhz = p.mhz;
					out[n].usb = p.mode == RadioMode::USB ? 1 : 0;
				}
				++n;
			}
		}
	}
	return n;
}

int32_t cg_operator_notice(int32_t part, char *out, int32_t size) {
	const OperatorNotice &n = operator_notice();
	std::string text;
	switch (part) {
	case 0: text = n.title; break;
	case 1: text = n.intro; break;
	case 2:
		for (const std::string &p : n.points)
			text += (text.empty() ? "" : "\n") + p;
		break;
	case 3: text = n.closing; break;
	default: break;
	}
	if (out && size > 0)
		copy_text(out, size_t(size), text);
	return int32_t(text.size());
}

int32_t cg_demo(int32_t part, char *out, int32_t size) {
	const DemoScene &d = demo_scene();
	std::string text;
	switch (part) {
	case 0: text = d.my_call; break;
	case 1: text = d.my_grid; break;
	case 2: text = d.band; break;
	case 3: text = std::to_string(d.freq_mhz); break;
	case 4: text = d.other_call; break;
	case 5: text = d.other_grid; break;
	case 6: text = d.draft; break;
	case 7:
		for (const DemoMessage &m : d.messages) {
			const char *kind = m.kind == DemoMessage::Kind::Received ? "R"
				: m.kind == DemoMessage::Kind::Sent ? "S" : "I";
			text += (text.empty() ? "" : "\n") + std::string(kind) + '\t' + m.call + '\t' + m.info + '\t' +
				m.text + '\t' + std::to_string(m.seconds_ago);
		}
		break;
	default: break;
	}
	if (out && size > 0)
		copy_text(out, size_t(size), text);
	return int32_t(text.size());
}

int32_t cg_operator_notice_version(void) {
	return kOperatorNoticeVersion;
}

int32_t cg_adif_bands(char *out, int32_t size) {
	std::string all;
	for (const std::string &b : adif_vhf_uhf_bands())
		all += (all.empty() ? "" : " ") + b;
	if (out && size > 0)
		copy_text(out, size_t(size), all);
	return int32_t(all.size());
}

int32_t cg_adif_band(double mhz, char *out, int32_t size) {
	std::string b = adif_band(mhz);
	if (out && size > 0)
		copy_text(out, size_t(size), b);
	return int32_t(b.size());
}

int32_t cg_valid_call(const char *call_sign) {
	return call_sign && validate_call_sign(call_sign).empty() ? 1 : 0;
}

int32_t cg_header_call(const char *call_sign, char *out, int32_t size) {
	std::string h = call_sign ? header_call_sign(call_sign) : std::string();
	if (out && size > 0)
		copy_text(out, size_t(size), h);
	return int32_t(h.size());
}

int32_t cg_same_station(const char *a, const char *b) {
	return a && b && same_station(a, b) ? 1 : 0;
}

int32_t cg_format_gga(double latitude, double longitude, int32_t has_altitude, double altitude_m,
	int32_t satellites, double hdop, int64_t utc_ms, char *out, int32_t size) {
	GpsFix f;
	f.latitude = latitude;
	f.longitude = longitude;
	f.has_altitude = has_altitude != 0;
	f.altitude_m = altitude_m;
	f.satellites = satellites;
	f.hdop = hdop;
	f.utc_ms = utc_ms;
	std::string s = format_gga(f);
	if (out && size > 0)
		copy_text(out, size_t(size), s);
	return int32_t(s.size());
}

int32_t cg_valid_grid(const char *grid) {
	return grid && valid_gridsquare(grid) ? 1 : 0;
}

int32_t cg_names_call(const char *text, const char *call_sign) {
	return text && call_sign && message_names_call(text, call_sign) ? 1 : 0;
}

namespace {
std::mutex alert_mutex;
AudioEngine *alert_audio = nullptr;  // opened on the first ding
}

int32_t cg_call_alert(const char *device) {
	std::lock_guard<std::mutex> lock(alert_mutex);
	std::string error, note;
	if (!alert_audio) {
		alert_audio = new AudioEngine;
		if (!alert_audio->init(error)) {
			delete alert_audio;
			alert_audio = nullptr;
			return -1;
		}
	}
	const int rate = 48000;
	return alert_audio->play(call_alert_sound(rate, 1), device ? device : "", rate, 1, error, note) ? 0 : -1;
}

void cg_call_alert_stop(void) {
	std::lock_guard<std::mutex> lock(alert_mutex);
	if (alert_audio)
		alert_audio->stop_playback();
}

int32_t cg_is_cq_call(const char *text) {
	return text && is_cq_call(text) ? 1 : 0;
}

int32_t cg_grid_in_message(const char *text, char *out, int32_t size) {
	std::string g = text ? grid_in_message(text) : std::string();
	if (out && size > 0)
		copy_text(out, size_t(size), g);
	return int32_t(g.size());
}

}
