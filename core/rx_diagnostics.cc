/*
Why a transmission did (not) decode; see rx_diagnostics.hh
*/

#include "rx_diagnostics.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <system_error>

#include "modem.hh"
#include "wav.hh"

namespace chattergram {

namespace {

// Matches dsp/decoder.hh.
constexpr int kPreambleCarriers = 255;
constexpr int kPayloadCarriers = 256;

// The payload's carriers are this far apart: rate / symbol_length, with
// symbol_length = 1280 * rate / 8000.
constexpr float kCarrierSpacingHz = 8000.0f / 1280;

float db(float ratio) {
	return 10 * std::log10(std::max(ratio, 1e-12f));
}

float dbfs(float amplitude) {
	return amplitude > 0 ? std::max(20 * std::log10(amplitude), -120.0f) : -120.0f;
}

// Signal power over error power of points measured against the nearest
// ideal point.
struct Quality {
	double signal = 0, error = 0;

	void add_bpsk(float re, float im) {
		float hard = re < 0 ? -1 : 1;
		signal += 1;
		error += (re - hard) * (re - hard) + im * im;
	}

	void add_qpsk(float re, float im) {
		constexpr float a = 0.70710678f;
		float hr = re < 0 ? -a : a, hi = im < 0 ? -a : a;
		signal += 1;
		error += (re - hr) * (re - hr) + (im - hi) * (im - hi);
	}

	// Signal over error power in dB: biased, since a point pushed past
	// the decision boundary counts as close to the wrong ideal point.
	float raw_db() const {
		return error > 0 ? db(float(signal / error)) : 60;
	}
};

struct Calibration {
	float raw, snr;
};

// Raw quality against the SNR of the white noise channel that produced it,
// in a 2500 Hz bandwidth (the convention of FT8 and other weak signal
// modes), measured with `rx_diagnostics_tests --calibrate`.
constexpr Calibration kQpsk[] = {
	{2.9f, -2.0f}, {3.05f, -1.0f}, {3.2f, 0.0f}, {3.4f, 1.0f}, {3.6f, 2.0f}, {3.9f, 3.0f},
	{4.25f, 4.0f}, {4.7f, 5.0f}, {5.3f, 6.0f}, {6.0f, 7.0f}, {6.75f, 8.0f}, {7.65f, 9.0f},
	{8.65f, 10.0f}, {9.65f, 11.0f}, {10.7f, 12.0f}, {12.7f, 14.0f}, {14.7f, 16.0f},
	{16.6f, 18.0f}, {18.4f, 20.0f}, {20.1f, 22.0f}};
constexpr Calibration kBpsk[] = {
	{0.9f, -2.0f}, {1.4f, 0.0f}, {2.3f, 2.0f}, {3.5f, 4.0f}, {5.0f, 6.0f}, {6.8f, 8.0f},
	{8.7f, 10.0f}, {10.8f, 12.0f}, {12.9f, 14.0f}, {14.9f, 16.0f}, {17.0f, 18.0f},
	{18.9f, 20.0f}, {20.9f, 22.0f}};

template<size_t N>
float calibrated(float raw, const Calibration (&t)[N]) {
	if (raw <= t[0].raw)
		return t[0].snr;
	for (size_t i = 1; i < N; ++i)
		if (raw <= t[i].raw)
			return t[i - 1].snr + (raw - t[i - 1].raw) * (t[i].snr - t[i - 1].snr) / (t[i].raw - t[i - 1].raw);
	return raw + (t[N - 1].snr - t[N - 1].raw);
}

float snr_qpsk(const Quality &q) {
	return calibrated(q.raw_db(), kQpsk);
}

float snr_bpsk(const Quality &q) {
	return calibrated(q.raw_db(), kBpsk);
}

// The SNR a mode needs: where half the transmissions decode in white noise
// (the same calibration run).
float needed_snr(int mode) {
	switch (mode) {
		case 14:
			return 4.8f;
		case 15:
			return 3.5f;
		case 16:
			return 1.6f;
	}
	return 0;
}

std::string fmt(const char *format, double a) {
	char buf[64];
	std::snprintf(buf, sizeof buf, format, a);
	return buf;
}

std::string hz_range(const Diagnostics &d, int first, int last) {
	float lo = d.band_low_hz + first * d.band_width_hz;
	float hi = d.band_low_hz + (last + 1) * d.band_width_hz;
	return fmt("%.0f", std::max(lo, 0.0f)) + "–" + fmt("%.0f Hz", hi);
}

float median(std::vector<float> v) {
	if (v.empty())
		return 0;
	std::sort(v.begin(), v.end());
	return v[v.size() / 2];
}

bool failed(Event::Type t) {
	return t == Event::Type::DecodeFailed || t == Event::Type::PreambleFail;
}

}

void analyze_points(const float *preamble, const float *payload, bool with_payload, int mode,
		float center_hz, int rate, Diagnostics &d) {
	(void) rate;  // the carrier spacing is the same at every rate
	Quality pre;
	for (int i = 0; i < kPreambleCarriers; ++i)
		pre.add_bpsk(preamble[2 * i], preamble[2 * i + 1]);
	d.has_preamble = true;
	d.preamble_snr_db = snr_bpsk(pre);
	d.needed_snr_db = needed_snr(mode);

	Quality bands[kDiagBands];
	int carriers;
	if (with_payload) {
		carriers = kPayloadCarriers;
		Quality all;
		for (int s = 0; s < kDiagSymbols; ++s) {
			Quality sym;
			for (int c = 0; c < carriers; ++c) {
				const float *p = payload + 2 * (s * carriers + c);
				sym.add_qpsk(p[0], p[1]);
				all.add_qpsk(p[0], p[1]);
				bands[c * kDiagBands / carriers].add_qpsk(p[0], p[1]);
			}
			d.symbol_snr_db[s] = snr_qpsk(sym);
		}
		d.has_payload = true;
		d.payload_snr_db = snr_qpsk(all);
	} else {
		carriers = kPreambleCarriers;
		for (int c = 0; c < carriers; ++c)
			bands[c * kDiagBands / carriers].add_bpsk(preamble[2 * c], preamble[2 * c + 1]);
	}
	for (int b = 0; b < kDiagBands; ++b)
		d.band_snr_db[b] = with_payload ? snr_qpsk(bands[b]) : snr_bpsk(bands[b]);
	d.band_width_hz = carriers * kCarrierSpacingHz / kDiagBands;
	d.band_low_hz = center_hz - carriers * kCarrierSpacingHz / 2;
}

std::string diagnosis_summary(const Event &ev) {
	const Diagnostics &d = ev.diag;
	std::vector<std::string> parts;
	if (!failed(ev.type) && ev.type != Event::Type::Received)
		return {};
	if (d.has_payload || d.has_preamble) {
		float snr = d.has_payload ? d.payload_snr_db : d.preamble_snr_db;
		std::string s = fmt("SNR %.1f dB", snr);
		if (!d.has_payload)
			s += " (preamble)";
		else if (d.needed_snr_db > 0)
			s += fmt(" (needs about %.0f)", d.needed_snr_db);
		parts.push_back(s);
	}
	if (d.has_level) {
		std::string s = fmt("peak %.1f dBFS", d.peak_dbfs);
		if (d.clipped_percent > 0)
			s += fmt(", %.1f%% clipped", d.clipped_percent);
		parts.push_back(s);
		float above = d.signal_rms_dbfs - d.noise_rms_dbfs;
		// Digital silence (a file, a muted input) has no noise to compare.
		if (above > 0.5f && d.noise_rms_dbfs > -90)
			parts.push_back(fmt("%.0f dB above the noise", above));
	}
	if (ev.cfo != 0 && ev.type != Event::Type::PreambleFail)
		parts.push_back(fmt("center %.0f Hz", ev.cfo));
	std::string out;
	for (const auto &p : parts)
		out += (out.empty() ? "" : " · ") + p;
	return out;
}

std::vector<std::string> diagnosis_hints(const Event &ev) {
	const Diagnostics &d = ev.diag;
	std::vector<std::string> hints;
	bool fail = failed(ev.type);
	bool ok = ev.type == Event::Type::Received;
	if (!fail && !ok)
		return hints;

	bool clipping = d.has_level && (d.clipped_percent >= 0.05f || d.peak_dbfs > -0.3f);
	if (clipping)
		hints.push_back("Your input is clipping: turn down the radio's volume or the input level "
			"(aim for peaks around -10 dBFS).");
	bool quiet = d.has_level && d.signal_rms_dbfs < -55;
	if (quiet)
		hints.push_back("Your input is very quiet: turn up the radio's volume or the input level.");

	if (ok) {
		if (d.has_payload && d.needed_snr_db > 0 && d.payload_snr_db < d.needed_snr_db + 2)
			hints.push_back("This one barely decoded: little margin left.");
		return hints;
	}

	if (!d.has_preamble)
		return hints;
	float snr = d.has_payload ? d.payload_snr_db : d.preamble_snr_db;
	bool known_noise = d.has_level && d.noise_rms_dbfs > -90;
	float above = known_noise ? d.signal_rms_dbfs - d.noise_rms_dbfs : 0;

	// Part of the band much worse than the rest: filters or interference.
	std::vector<float> bands(d.band_snr_db, d.band_snr_db + kDiagBands);
	float mid = median(bands);
	constexpr float kWorse = 6;
	bool low = bands.front() < mid - kWorse, high = bands.back() < mid - kWorse;
	bool band_hint = false;
	if (low || high) {
		int first = 0, last = kDiagBands - 1;
		if (low)
			while (first + 1 < kDiagBands && bands[first + 1] < mid - kWorse)
				++first;
		if (high)
			while (last > 0 && bands[last - 1] < mid - kWorse)
				--last;
		std::string where = low && high ? "both ends of the signal (below " + fmt("%.0f Hz", d.band_low_hz + (first + 1) * d.band_width_hz) +
				" and above " + fmt("%.0f Hz)", d.band_low_hz + last * d.band_width_hz)
			: low ? "the low end of the signal (" + hz_range(d, 0, first) + ")"
			: "the high end of the signal (" + hz_range(d, last, kDiagBands - 1) + ")";
		hints.push_back("Much weaker at " + where + ": the audio path cuts it, e.g. a narrow filter, "
			"FM pre/de-emphasis, or a microphone or speaker instead of a data port. Use flat audio "
			"(data port, 9600/packet audio setting) or keep the carrier near 1500 Hz.");
		band_hint = true;
	} else {
		int worst = int(std::min_element(bands.begin(), bands.end()) - bands.begin());
		if (bands[worst] < mid - kWorse) {
			hints.push_back("Much weaker around " + hz_range(d, worst, worst) +
				": interference or a notch filter there.");
			band_hint = true;
		}
	}

	// The quality changed during the transmission: fading or a cut-off end.
	bool time_hint = false;
	if (d.has_payload) {
		const float *s = d.symbol_snr_db;
		float best = *std::max_element(s, s + kDiagSymbols);
		if (s[kDiagSymbols - 1] < best - kWorse && s[kDiagSymbols - 1] <= s[0]) {
			hints.push_back("The signal fell apart toward the end: the sender's PTT may release too "
				"early (raise the PTT tail or VOX delay), or the signal faded.");
			time_hint = true;
		} else if (*std::min_element(s, s + kDiagSymbols) < best - kWorse) {
			hints.push_back("The quality dropped during the transmission: fading (mobile or moving "
				"station, flutter) or a burst of interference.");
			time_hint = true;
		}
	}

	if (!band_hint && !time_hint && !clipping && !quiet) {
		if (known_noise && above >= 20)
			hints.push_back("Loud but distorted: the signal was well above the noise yet arrived "
				"damaged. Likely the sender's audio is overdriven (ALC should barely move; on FM, "
				"too much deviation) or audio processing is on (speech compressor, noise reduction). "
				"Ask them to lower their transmit audio.");
		else if (known_noise && above < 10)
			hints.push_back("Too weak: the signal barely rose above the noise. More power, a better "
				"antenna or a quieter frequency would help.");
		else
			hints.push_back("Weak or distorted: check both the sender's transmit audio (not "
				"overdriven) and the signal strength.");
	}
	if (ev.type == Event::Type::DecodeFailed && d.has_payload && d.needed_snr_db > 0 && snr >= d.needed_snr_db + 3)
		hints.push_back("The average quality was enough; the damage was in part of the signal.");
	return hints;
}

std::string diagnosis_text(const Event &ev) {
	std::string out = diagnosis_summary(ev);
	for (const auto &h : diagnosis_hints(ev))
		out += (out.empty() ? "" : "\n") + h;
	return out;
}

// InputMeter

InputMeter::InputMeter(int rate) : rate(rate), block_frames(std::max(rate / 50, 1)),
	max_blocks(size_t(10 * rate / block_frames)) {}

void InputMeter::feed(const int16_t *samples, size_t frames, Channel channel) {
	int ch = channel_count(channel);
	for (size_t i = 0; i < frames; ++i) {
		const int16_t *f = samples + i * ch;
		int first = 0, count = ch;
		if (channel == Channel::Left)
			count = 1;
		else if (channel == Channel::Right)
			first = 1, count = 1;
		for (int c = first; c < first + count; ++c) {
			int v = f[c];
			float a = std::abs(v) / 32768.0f;
			current.peak = std::max(current.peak, a);
			current.sum_sq += a * a / count;
			if (v >= 32767 || v <= -32767)
				++current.clipped;
		}
		if (++current.frames == block_frames) {
			blocks.push_back(current);
			current = Block{};
			if (blocks.size() > max_blocks)
				blocks.pop_front();
		}
	}
}

InputLevel InputMeter::level() const {
	InputLevel l;
	size_t n = std::min<size_t>(blocks.size(), 5);
	float peak = 0, sum = 0;
	int frames = 0;
	for (size_t i = blocks.size() - n; i < blocks.size(); ++i) {
		peak = std::max(peak, blocks[i].peak);
		sum += blocks[i].sum_sq;
		frames += blocks[i].frames;
	}
	l.peak_dbfs = dbfs(peak);
	l.rms_dbfs = frames ? dbfs(std::sqrt(sum / frames)) : -120;
	size_t second = std::min<size_t>(blocks.size(), 50);
	for (size_t i = blocks.size() - second; i < blocks.size(); ++i)
		if (blocks[i].clipped)
			l.clipping = true;
	return l;
}

void InputMeter::measure(size_t frames, Diagnostics &d) const {
	if (blocks.empty())
		return;
	size_t n = std::min(blocks.size(), std::max<size_t>(1, frames / block_frames));
	float peak = 0;
	long clipped = 0, total = 0;
	std::vector<float> rms;
	for (size_t i = blocks.size() - n; i < blocks.size(); ++i) {
		const Block &b = blocks[i];
		peak = std::max(peak, b.peak);
		clipped += b.clipped;
		total += b.frames;
		rms.push_back(std::sqrt(b.sum_sq / b.frames));
	}
	// The window also holds some of what came before and after the
	// transmission: its loud part is the signal.
	std::sort(rms.begin(), rms.end());
	float signal = rms[rms.size() * 3 / 4];
	std::vector<float> all;
	for (const Block &b : blocks)
		all.push_back(std::sqrt(b.sum_sq / b.frames));
	std::sort(all.begin(), all.end());
	float noise = all[all.size() / 10];
	d.has_level = true;
	d.peak_dbfs = dbfs(peak);
	d.signal_rms_dbfs = dbfs(signal);
	d.noise_rms_dbfs = dbfs(noise);
	d.clipped_percent = total ? 100.0f * clipped / total : 0;
}

// RxCapture

namespace {

constexpr int kRecordRate = 8000;
constexpr double kPi = 3.14159265358979323846;

// Windowed sinc low pass at 3.7 kHz, then resampled to 8 kHz.
std::vector<int16_t> to_8khz(const std::vector<int16_t> &in, int rate) {
	if (rate == kRecordRate)
		return in;
	const double ratio = double(rate) / kRecordRate;
	const double fc = 3700.0 / rate;  // cycles per input sample
	const int half = int(std::ceil(16 * ratio));
	size_t n_out = size_t(in.size() / ratio);
	std::vector<int16_t> out(n_out);
	for (size_t n = 0; n < n_out; ++n) {
		double t = n * ratio;
		long first = long(std::floor(t)) - half + 1, last = long(std::floor(t)) + half;
		double sum = 0, weight = 0;
		for (long k = std::max(first, 0L); k <= last && k < long(in.size()); ++k) {
			double x = t - k;
			double sinc = x == 0 ? 2 * fc : std::sin(2 * kPi * fc * x) / (kPi * x);
			double w = 0.42 + 0.5 * std::cos(kPi * x / half) + 0.08 * std::cos(2 * kPi * x / half);
			sum += in[k] * sinc * w;
			weight += sinc * w;
		}
		double v = weight != 0 ? sum / weight : 0;
		out[n] = int16_t(std::clamp(std::lround(v), -32768L, 32767L));
	}
	return out;
}

std::string utc_stamp() {
	std::time_t t = std::time(nullptr);
	std::tm utc{};
#ifdef _WIN32
	gmtime_s(&utc, &t);
#else
	gmtime_r(&t, &utc);
#endif
	char stamp[32];
	std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &utc);
	return stamp;
}

}

RxCapture::RxCapture(int rate, int channels) : rate(rate), channels(channels),
	capacity(size_t(12) * rate * channels) {}

void RxCapture::set(const std::string &dir, Recording m, RecordingLimits l) {
	folder = dir;
	limits = l;
	mode = dir.empty() ? Recording::Off : m;
	if (mode == Recording::Off) {
		ring.clear();
		ring.shrink_to_fit();
		head = filled = 0;
		pending = false;
	}
}

void RxCapture::feed(const int16_t *samples, size_t frames) {
	total += frames;
	if (mode == Recording::Off)
		return;
	if (ring.size() != capacity)
		ring.assign(capacity, 0);
	size_t n = frames * channels;
	for (size_t i = 0; i < n; ++i) {
		ring[head] = samples[i];
		head = (head + 1) % capacity;
	}
	filled = std::min(capacity, filled + n);
	if (pending)
		wait = wait > frames ? wait - frames : 0;
}

void RxCapture::mark_start() {
	start_mark = total;
	marked = true;
}

void RxCapture::trigger(bool failed, const std::string &call_sign, float center_hz) {
	if (mode == Recording::Off || (mode == Recording::Failed && !failed))
		return;
	if (!pending) {
		call = call_sign;
		center = center_hz;
		pending_failed = false;
		pending_start = marked ? start_mark : total;
	}
	marked = false;
	pending = true;
	pending_failed = pending_failed || failed;
	// A failed header leaves the rest of the transmission still to come.
	wait = size_t(rate) * (failed && call_sign.empty() ? 2 : 1);
}

std::vector<int16_t> RxCapture::recent(size_t frames) const {
	size_t n = std::min(frames * channels, filled);
	std::vector<int16_t> out(n);
	size_t start = (head + capacity - n) % capacity;
	for (size_t i = 0; i < n; ++i)
		out[i] = ring[(start + i) % capacity];
	return out;
}

size_t RxCapture::onset(size_t mark_ago, size_t limit) const {
	// 20 ms blocks of the first channel; the noise is the quietest tenth.
	size_t block = std::max(rate / 50, 1);
	std::vector<int16_t> all = recent(filled / channels);
	size_t frames = all.size() / channels;
	std::vector<float> rms;
	for (size_t b = 0; (b + 1) * block <= frames; ++b) {
		double sum = 0;
		for (size_t i = b * block; i < (b + 1) * block; ++i)
			sum += double(all[i * channels]) * all[i * channels];
		rms.push_back(float(std::sqrt(sum / block)));
	}
	if (rms.empty() || mark_ago >= frames)
		return std::min(mark_ago, frames);
	std::vector<float> sorted = rms;
	std::sort(sorted.begin(), sorted.end());
	float loud = 2 * sorted[sorted.size() / 10];  // 6 dB above the noise
	// Walk back from the preamble while the signal stays loud.
	long b = long((frames - mark_ago) / block);
	long stop = long((frames - std::min(limit, frames)) / block);
	while (b > stop && b - 1 < long(rms.size()) && rms[b - 1] > loud)
		--b;
	return frames - size_t(b) * block;
}

bool RxCapture::poll(Saved &out, std::string &error, bool now) {
	if (!pending || (wait > 0 && !now) || filled == 0)
		return false;
	pending = false;
	namespace fs = std::filesystem;

	// From where the signal rose before the preamble (at most 6 s back,
	// the longest leading noise is 4 s), or 5 symbols before it, whichever
	// is earlier, with half a second to spare.
	size_t symbol = size_t(frames_per_symbol(rate));
	size_t mark_ago = size_t(total - pending_start);
	size_t from = std::max(onset(mark_ago, mark_ago + 6 * size_t(rate)), mark_ago + 5 * symbol) + rate / 2;
	Wav wav;
	wav.channels = channels;
	wav.rate = rate;
	wav.samples = recent(from);
	// At 8 kHz when the signal fits below 3.7 kHz: a fifth of the size.
	if (channels == 1 && std::abs(center) + 900 < 3700) {
		wav.samples = to_8khz(wav.samples, rate);
		wav.rate = kRecordRate;
	}

	std::error_code ec;
	fs::create_directories(folder, ec);
	std::string name = "rx-" + utc_stamp();
	std::string who;
	for (char c : call)
		if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
			who += c;
	if (!who.empty())
		name += "-" + who;
	if (pending_failed)
		name += "-failed";
	fs::path path = fs::path(folder) / (name + ".wav");
	for (int i = 2; fs::exists(path, ec); ++i)
		path = fs::path(folder) / (name + "-" + std::to_string(i) + ".wav");
	if (!write_wav(path.string(), wav, error))
		return false;

	// Keep the folder within the limits, oldest out first; the new one stays.
	struct File {
		fs::path path;
		fs::file_time_type time;
		uint64_t size;
	};
	std::vector<File> files;
	uint64_t bytes = 0;
	for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
		std::string f = it->path().filename().string();
		if (f.rfind("rx-", 0) != 0 || it->path().extension() != ".wav")
			continue;
		std::error_code e2;
		File file{it->path(), fs::last_write_time(it->path(), e2), fs::file_size(it->path(), e2)};
		if (e2)
			continue;
		files.push_back(file);
		bytes += file.size;
	}
	std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.time < b.time; });
	uint64_t max_bytes = uint64_t(std::max(limits.max_megabytes, 1)) << 20;
	size_t max_files = size_t(std::max(limits.max_files, 1));
	for (size_t i = 0; i + 1 < files.size() && (bytes > max_bytes || files.size() - i > max_files); ++i) {
		fs::remove(files[i].path, ec);
		bytes -= files[i].size;
	}
	out.path = path.string();
	out.failed = pending_failed;
	return true;
}

}
