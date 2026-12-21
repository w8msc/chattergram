/*
Reception diagnostics: the explanations for damaged signals, the input
meter and the recording of failed receptions

Run with --calibrate to print the measured quality against the decode
rate for each mode (the numbers behind needed_snr() in rx_diagnostics.cc).
*/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "modem.hh"
#include "wav.hh"

using namespace chattergram;

namespace {

int failures = 0, checks = 0;
bool verbose = false;  // -v: print the diagnosis of each scenario

void show(const char *scenario, const Event *e) {
	if (verbose && e)
		std::printf("%s: %s\n  %s\n", scenario, to_string(e->type), diagnosis_text(*e).c_str());
}

#define CHECK(cond, ...) do { \
	++checks; \
	if (!(cond)) { \
		++failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
		std::fprintf(stderr, __VA_ARGS__); \
		std::fputc('\n', stderr); \
	} \
} while (0)

constexpr int kRate = 8000;

// A message of n bytes, which picks the mode: up to 85 bytes mode 16,
// up to 128 mode 15, else mode 14.
std::string message(int n) {
	std::string m;
	for (int i = 0; i < n; ++i)
		m += char('a' + i % 26);
	return m;
}

using Shape = std::function<void(std::vector<double> &)>;

// Encodes, scales to `level` of full scale (RMS), shapes, adds white noise
// `snr_db` below the signal, clips to 16 bits and decodes.
std::vector<Event> run(const std::string &msg, double snr_db, unsigned seed, const Shape &shape = {},
		double level = 0.1, const std::string &capture = {}, Recording mode = Recording::Failed) {
	EncoderSettings settings;
	settings.noise_symbols = 0;
	std::vector<int16_t> tx = encode(kRate, msg, "N0CALL", settings);
	std::vector<double> sig(kRate + tx.size() + kRate, 0.0);
	double power = 0;
	for (size_t i = 0; i < tx.size(); ++i) {
		sig[kRate + i] = tx[i];
		power += double(tx[i]) * tx[i];
	}
	double rms = std::sqrt(power / tx.size());
	for (double &v : sig)
		v *= level * 32768 / rms;
	if (shape)
		shape(sig);
	std::mt19937 rng(seed);
	std::normal_distribution<double> noise(0, level * 32768 * std::pow(10, -snr_db / 20));
	std::vector<int16_t> rx(sig.size());
	for (size_t i = 0; i < sig.size(); ++i)
		rx[i] = int16_t(std::clamp(std::lround(sig[i] + noise(rng)), -32768L, 32767L));
	auto dec = Decoder::create(kRate);
	if (!capture.empty())
		dec->set_recording(capture, mode);
	std::vector<Event> events;
	auto h = [&](const Event &e) { events.push_back(e); };
	dec->feed(rx.data(), rx.size(), Channel::Mono, h);
	dec->flush(Channel::Mono, h);
	return events;
}

const Event *find(const std::vector<Event> &ev, Event::Type t) {
	for (const Event &e : ev)
		if (e.type == t)
			return &e;
	return nullptr;
}

bool any_hint(const Event &e, const char *needle) {
	for (const auto &h : diagnosis_hints(e))
		if (h.find(needle) != std::string::npos)
			return true;
	return false;
}

void calibrate() {
	for (int len : {60, 120, 170}) {
		std::printf("payload %d bytes\n", len);
		for (double snr = -4; snr <= 20; snr += 2) {
			int ok = 0, n = 20;
			double q_ok = 0, q_fail = 0;
			int fails = 0, pres = 0;
			double q_pre = 0;
			for (int s = 0; s < n; ++s) {
				auto ev = run(message(len), snr, 100 + s);
				for (const Event &e : ev)
					if (e.diag.has_preamble) {
						q_pre += e.diag.preamble_snr_db;
						++pres;
						break;
					}
				if (const Event *e = find(ev, Event::Type::Received)) {
					++ok;
					q_ok += e->diag.payload_snr_db;
				} else if (const Event *f = find(ev, Event::Type::DecodeFailed)) {
					++fails;
					q_fail += f->diag.payload_snr_db;
				}
			}
			// The signal fills 1600 of the 4000 Hz the noise spreads over;
			// in 2500 Hz that is 10 log10(4000 / 2500) = 2 dB more.
			std::printf("  %5.1f dB in 2500 Hz: %2d/%d decoded, SNR ok %5.1f, failed %5.1f (%d), preamble %5.1f\n",
				snr + 2.04, ok, n, ok ? q_ok / ok : 0, fails ? q_fail / fails : 0, fails, pres ? q_pre / pres : 0);
		}
	}
}

void test_clean() {
	auto ev = run(message(60), 30, 1);
	const Event *e = find(ev, Event::Type::Received);
	CHECK(e, "clean signal not decoded");
	show("clean", e);
	if (!e)
		return;
	CHECK(e->diag.has_payload && e->diag.payload_snr_db > 15, "quality %.1f", e->diag.payload_snr_db);
	CHECK(e->diag.has_level, "no level");
	CHECK(e->diag.peak_dbfs < -3 && e->diag.clipped_percent == 0, "peak %.1f", e->diag.peak_dbfs);
	CHECK(diagnosis_hints(*e).empty(), "hints for a clean signal: %s", diagnosis_text(*e).c_str());
	CHECK(diagnosis_summary(*e).find("SNR") != std::string::npos, "%s", diagnosis_summary(*e).c_str());
}

void test_weak() {
	// Mode 14 (170 bytes) at a channel SNR it can't decode.
	auto ev = run(message(170), 0, 2);
	const Event *e = find(ev, Event::Type::DecodeFailed);
	if (!e)
		e = find(ev, Event::Type::PreambleFail);
	CHECK(e, "weak signal: no failure event");
	show("weak", e);
	if (!e)
		return;
	CHECK(any_hint(*e, "weak") || any_hint(*e, "Weak"), "%s", diagnosis_text(*e).c_str());
}

void test_clipping() {
	// Twelve times too loud: hard clipped at full scale.
	auto ev = run(message(60), 30, 3, {}, 0.9);
	const Event *e = find(ev, Event::Type::Received);
	if (!e)
		e = find(ev, Event::Type::DecodeFailed);
	CHECK(e, "clipped: no event");
	show("clipping", e);
	if (!e)
		return;
	CHECK(e->diag.clipped_percent > 1, "clipped %.2f%%", e->diag.clipped_percent);
	CHECK(any_hint(*e, "clipping"), "%s", diagnosis_text(*e).c_str());
}

void test_high_end_cut() {
	// A steep low pass at 1900 Hz removes the top of the 700-2300 Hz signal.
	Shape lowpass = [](std::vector<double> &x) {
		for (int pass = 0; pass < 8; ++pass) {
			double a = std::exp(-2 * M_PI * 1700.0 / kRate), y = 0;
			for (double &v : x)
				v = y = (1 - a) * v + a * y;
		}
	};
	auto ev = run(message(170), 25, 4, lowpass, 0.05);
	const Event *e = find(ev, Event::Type::DecodeFailed);
	if (!e)
		e = find(ev, Event::Type::Received);
	if (!e)
		e = find(ev, Event::Type::PreambleFail);
	CHECK(e, "low passed: no event");
	show("high end cut", e);
	if (!e)
		return;
	CHECK(e->diag.band_snr_db[kDiagBands - 1] < e->diag.band_snr_db[2] - 6, "bands %.1f .. %.1f",
		e->diag.band_snr_db[2], e->diag.band_snr_db[kDiagBands - 1]);
	if (e->type != Event::Type::Received)
		CHECK(any_hint(*e, "high end"), "%s", diagnosis_text(*e).c_str());
}

void test_overdriven() {
	// The sender's audio is driven hard into its limiter: loud, but the
	// shape is gone (OFDM shrugs off mild overdrive; this is 26 dB too
	// much). The receiver's own level is fine.
	Shape overdrive = [](std::vector<double> &x) {
		double full = 0.1 * 32768;
		for (double &v : x)
			v = full * 0.5 * std::tanh(20 * v / full);
	};
	auto ev = run(message(170), 40, 8, overdrive);
	const Event *e = find(ev, Event::Type::DecodeFailed);
	if (!e)
		e = find(ev, Event::Type::PreambleFail);
	CHECK(e, "overdriven: no failure (%zu events)", ev.size());
	show("overdriven", e);
	if (!e)
		return;
	CHECK(any_hint(*e, "distorted"), "%s", diagnosis_text(*e).c_str());
	CHECK(!any_hint(*e, "clipping"), "%s", diagnosis_text(*e).c_str());
}

void test_cut_off_end() {
	// The sender's PTT drops in the second to last payload symbol.
	EncoderSettings settings;
	settings.noise_symbols = 0;
	size_t len = encode(kRate, message(170), "N0CALL", settings).size();
	Shape cut = [len](std::vector<double> &x) {
		size_t from = kRate + len - size_t(frames_per_symbol(kRate)) * 5 / 2;
		std::fill(x.begin() + from, x.end(), 0.0);
	};
	auto ev = run(message(170), 25, 5, cut);
	const Event *e = find(ev, Event::Type::DecodeFailed);
	CHECK(e, "cut off: no decode failure (%zu events)", ev.size());
	show("cut off end", e);
	if (!e)
		return;
	const float *s = e->diag.symbol_snr_db;
	CHECK(s[3] < s[0] - 6, "symbols %.1f %.1f %.1f %.1f", s[0], s[1], s[2], s[3]);
	CHECK(any_hint(*e, "toward the end"), "%s", diagnosis_text(*e).c_str());
}

void test_capture() {
	namespace fs = std::filesystem;
	fs::path dir = fs::temp_directory_path() / ("chattergram-rx-capture-" + std::to_string(std::random_device{}()));
	auto ev = run(message(170), 0, 6, {}, 0.1, dir.string());
	const Event *failed = find(ev, Event::Type::DecodeFailed);
	if (!failed)
		failed = find(ev, Event::Type::PreambleFail);
	const Event *saved = find(ev, Event::Type::AudioSaved);
	CHECK(failed, "no failure to record");
	CHECK(saved, "no recording");
	if (saved) {
		Wav wav;
		std::string err;
		CHECK(read_wav(saved->payload, wav, err), "%s", err.c_str());
		CHECK(wav.rate == kRate && wav.channels == 1 && wav.frames() > size_t(kRate), "%d Hz, %zu frames",
			wav.rate, wav.frames());
		std::string name = fs::path(saved->payload).filename().string();
		CHECK(name.rfind("rx-", 0) == 0 && name.find("-failed") != std::string::npos, "%s", name.c_str());
		CHECK(saved->failed, "not marked failed");
	}
	// A good reception records nothing.
	fs::path dir2 = dir / "clean";
	auto ok = run(message(60), 30, 7, {}, 0.1, dir2.string());
	CHECK(!find(ok, Event::Type::AudioSaved), "recorded a good reception");
	std::error_code ec;
	fs::remove_all(dir, ec);
}

void test_record_all() {
	namespace fs = std::filesystem;
	fs::path dir = fs::temp_directory_path() / ("chattergram-rx-all-" + std::to_string(std::random_device{}()));
	// At 48 kHz with 3 s of quiet noise before and after: the recording is
	// trimmed to the transmission and saved at 8 kHz.
	constexpr int rate = 48000;
	EncoderSettings settings;
	settings.noise_symbols = 6;
	std::vector<int16_t> tx = encode(rate, message(60), "K1ABC", settings);
	std::mt19937 rng(9);
	std::normal_distribution<double> noise(0, 30);
	std::vector<int16_t> rx(3 * rate, 0);
	rx.insert(rx.end(), tx.begin(), tx.end());
	rx.resize(rx.size() + 3 * rate, 0);
	for (int16_t &v : rx)
		v = int16_t(std::clamp(std::lround(v * 0.3 + noise(rng)), -32768L, 32767L));
	auto dec = Decoder::create(rate);
	dec->set_recording(dir.string(), Recording::All, {2, 100});
	std::vector<Event> ev;
	auto h = [&](const Event &e) { ev.push_back(e); };
	for (int round = 0; round < 3; ++round)
		dec->feed(rx.data(), rx.size(), Channel::Mono, h);
	dec->flush(Channel::Mono, h);
	int received = 0, saved = 0;
	std::string last;
	for (const Event &e : ev) {
		received += e.type == Event::Type::Received;
		if (e.type == Event::Type::AudioSaved) {
			++saved;
			last = e.payload;
			CHECK(!e.failed, "a good reception marked failed");
		}
	}
	CHECK(received == 3 && saved == 3, "%d received, %d recorded", received, saved);
	// Limited to 2 files: the oldest went.
	int files = 0;
	std::error_code ec;
	for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
		++files;
	CHECK(files == 2, "%d files kept", files);
	Wav wav;
	std::string err;
	CHECK(read_wav(last, wav, err), "%s", err.c_str());
	double seconds = wav.frames() / double(wav.rate ? wav.rate : 1);
	double tx_seconds = tx.size() / double(rate);
	CHECK(wav.rate == 8000, "%d Hz", wav.rate);
	CHECK(seconds > tx_seconds && seconds < tx_seconds + 3, "%.2f s for a %.2f s transmission", seconds, tx_seconds);
	// The 8 kHz recording still decodes.
	auto again = Decoder::create(wav.rate);
	int decoded = 0;
	auto count = [&](const Event &e) { decoded += e.type == Event::Type::Received; };
	again->feed(wav.samples.data(), wav.frames(), Channel::Mono, count);
	again->flush(Channel::Mono, count);
	CHECK(decoded == 1, "recording decoded %d times", decoded);
	fs::remove_all(dir, ec);
}

void test_meter() {
	auto dec = Decoder::create(kRate);
	std::vector<int16_t> tone(kRate);
	for (int i = 0; i < kRate; ++i)
		tone[i] = int16_t(std::lround(3277 * std::sin(2 * M_PI * 1000 * i / kRate)));  // -20 dBFS peak
	dec->feed(tone.data(), tone.size(), Channel::Mono, [](const Event &) {});
	InputLevel l = dec->input_level();
	CHECK(std::abs(l.peak_dbfs + 20) < 0.5, "peak %.2f", l.peak_dbfs);
	CHECK(std::abs(l.rms_dbfs + 23) < 0.5, "rms %.2f", l.rms_dbfs);
	CHECK(!l.clipping, "clipping");
	std::fill(tone.begin(), tone.end(), int16_t(32767));
	dec->feed(tone.data(), 400, Channel::Mono, [](const Event &) {});
	CHECK(dec->input_level().clipping, "no clipping");
}

}

int main(int argc, char **argv) {
	verbose = argc > 1 && std::strcmp(argv[1], "-v") == 0;
	if (argc > 1 && std::strcmp(argv[1], "--calibrate") == 0) {
		calibrate();
		return 0;
	}
	test_clean();
	test_weak();
	test_clipping();
	test_high_end_cut();
	test_cut_off_end();
	test_overdriven();
	test_capture();
	test_record_all();
	test_meter();
	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
