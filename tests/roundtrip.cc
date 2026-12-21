/*
Round trip tests: encode, pass through a simulated channel, decode
*/

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "modem.hh"
#include "wav.hh"

using namespace chattergram;

namespace {

int failures = 0, checks = 0;

#define CHECK(cond, ...) do { \
	++checks; \
	if (!(cond)) { \
		++failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
		std::fprintf(stderr, __VA_ARGS__); \
		std::fputc('\n', stderr); \
	} \
} while (0)

struct Channel_ {
	double snr_db = 1000;        // per sample SNR relative to the signal's RMS
	double cfo_hz = 0;           // frequency shift applied to the signal
	double lead_s = 0.5, tail_s = 0.5;
	unsigned seed = 1;
};

std::vector<Event> run(int rate, const std::string &msg, const std::string &call, const Channel_ &ch,
	Channel layout = Channel::Mono, EncoderSettings settings = {}) {
	// Generate I/Q so that a frequency shift can be applied exactly, then
	// project back onto the requested layout.
	bool shift = ch.cfo_hz != 0;
	Channel gen = shift ? Channel::Analytic : layout == Channel::Sum ? Channel::Mono : layout;
	std::vector<int16_t> tx = encode(rate, msg, call, settings, gen);
	if (tx.empty())
		return {};
	int gen_ch = channel_count(gen);
	size_t frames = tx.size() / gen_ch;

	std::vector<double> sig(frames);
	std::vector<double> sig2(frames); // second channel for stereo layouts without shift
	double power = 0;
	for (size_t i = 0; i < frames; ++i) {
		if (shift) {
			double w = 2 * M_PI * ch.cfo_hz * i / rate;
			double re = tx[2 * i], im = tx[2 * i + 1];
			sig[i] = re * std::cos(w) - im * std::sin(w);
			sig2[i] = re * std::sin(w) + im * std::cos(w);
		} else if (gen_ch == 1) {
			sig[i] = tx[i];
		} else {
			sig[i] = tx[2 * i];
			sig2[i] = tx[2 * i + 1];
		}
		power += sig[i] * sig[i] + sig2[i] * sig2[i];
	}
	power /= frames * (layout == Channel::Analytic ? 2 : 1);

	std::mt19937 rng(ch.seed);
	std::normal_distribution<double> gauss(0, std::sqrt(power / std::pow(10, ch.snr_db / 10)));
	size_t lead = ch.lead_s * rate, tail = ch.tail_s * rate;
	size_t total = lead + frames + tail;
	int out_ch = channel_count(layout);
	std::vector<int16_t> rx(total * out_ch);
	auto clip = [](double x) { return int16_t(std::lround(std::fmax(-32768, std::fmin(32767, x)))); };
	for (size_t i = 0; i < total; ++i) {
		double a = 0, b = 0;
		if (i >= lead && i < lead + frames) {
			a = sig[i - lead];
			b = sig2[i - lead];
		}
		switch (layout) {
			case Channel::Mono:
				rx[i] = clip(a + gauss(rng));
				break;
			case Channel::Left:
				rx[2 * i] = clip(a + gauss(rng));
				rx[2 * i + 1] = clip(gauss(rng));
				break;
			case Channel::Right:
				// Signal was generated on the right channel (or rotated I/Q).
				rx[2 * i] = clip(gauss(rng));
				rx[2 * i + 1] = clip((shift ? a : b) + gauss(rng));
				break;
			case Channel::Sum:
				rx[2 * i] = clip(a / 2 + gauss(rng));
				rx[2 * i + 1] = clip(a / 2 + gauss(rng));
				break;
			case Channel::Analytic:
				rx[2 * i] = clip(a + gauss(rng));
				rx[2 * i + 1] = clip(b + gauss(rng));
				break;
		}
	}

	auto decoder = Decoder::create(rate);
	std::vector<Event> events;
	// Feed in odd sized blocks to exercise the facade's re-chunking.
	size_t pos = 0, block = 997;
	while (pos < total) {
		size_t n = std::min(block, total - pos);
		decoder->feed(rx.data() + pos * out_ch, n, layout, [&](const Event &e) { events.push_back(e); });
		pos += n;
	}
	return events;
}

const Event *find(const std::vector<Event> &evs, Event::Type t) {
	for (const auto &e : evs)
		if (e.type == t)
			return &e;
	return nullptr;
}

std::string text(size_t n) {
	std::string s;
	const char *words[] = {"rattle", "gram ", "über ", "73 ", "de ", "QSL? "};
	for (size_t i = 0; s.size() < n; ++i)
		s += words[i % 6];
	return std::string(truncate_payload(s.substr(0, n + 8)).substr(0, n));
}

void expect_message(int rate, const std::string &msg, const Channel_ &ch, Channel layout, int mode, const char *label) {
	auto evs = run(rate, msg, "n0call", ch, layout);
	const Event *rx = find(evs, Event::Type::Received);
	CHECK(rx, "%s rate=%d len=%zu: nothing received (%zu events)", label, rate, msg.size(), evs.size());
	if (!rx)
		return;
	CHECK(rx->payload == msg, "%s rate=%d: payload mismatch\n  sent: %s\n  got:  %s", label, rate, msg.c_str(), rx->payload.c_str());
	CHECK(rx->call_sign == "N0CALL", "%s rate=%d: call sign '%s'", label, rate, rx->call_sign.c_str());
	CHECK(rx->mode == mode, "%s rate=%d: mode %d, expected %d", label, rate, rx->mode, mode);
	if (ch.cfo_hz != 0)
		CHECK(std::fabs(rx->cfo - (1500 + ch.cfo_hz)) < 2, "%s rate=%d: cfo %.2f, expected %.2f", label, rate, rx->cfo, 1500 + ch.cfo_hz);
	CHECK(find(evs, Event::Type::Sync), "%s rate=%d: no sync event before received", label, rate);
}

void test_helpers() {
	CHECK(validate_call_sign("ANONYMOUS").empty(), "default call sign rejected");
	CHECK(validate_call_sign("n0 call").empty(), "lowercase/space rejected");
	CHECK(!validate_call_sign("").empty(), "empty accepted");
	CHECK(!validate_call_sign("   ").empty(), "all spaces accepted");
	CHECK(!validate_call_sign("TOOLONGCALL").empty(), "10+ chars accepted");
	CHECK(!validate_call_sign("N0-CALL").empty(), "dash accepted");

	// Calls with a prefix or suffix: accepted, the base call goes on the air.
	for (auto [call, header] : std::vector<std::pair<const char *, const char *>>{
		     {"W8MSC", "W8MSC"}, {"n0 call", "n0 call"}, {"W8MSC/P", "W8MSC"}, {"W8MSC/QRP", "W8MSC"},
		     {"VE3/W8MSC", "W8MSC"}, {"KH6/W1AW/P", "W1AW"}, {"W1AW/4", "W1AW"}, {"w8msc/m", "w8msc"},
		     {"VE3/W8MSC/QRP", "W8MSC"}}) {
		CHECK(validate_call_sign(call).empty(), "%s rejected: %s", call, validate_call_sign(call).c_str());
		CHECK(header_call_sign(call) == header, "%s: header '%s', expected %s", call,
			header_call_sign(call).c_str(), header);
	}
	CHECK(same_station("W8MSC", "w8msc/p") && same_station("VE3/W8MSC", "W8MSC/M") && same_station("W1AW", "W1AW"),
		"same station not matched");
	CHECK(!same_station("W8MSC", "W1AW") && !same_station("", "") && !same_station("W8MSC", "W8MSC//P"),
		"different stations matched");
	for (const char *bad : {"/P", "W8MSC/", "W8MSC//P", "/", "W8MSC /P", "W8MSC/P X", "VE3/W8MSCABCDE",
		     "VE3/W8MSC/QRP/MM", "N0-CALL/P"}) {
		CHECK(!validate_call_sign(bad).empty(), "%s accepted", bad);
		CHECK(header_call_sign(bad).empty(), "%s: header '%s' for an invalid call", bad, header_call_sign(bad).c_str());
	}

	std::string euro(85, 'x');
	euro += "\xE2\x82\xAC"; // €, straddles nothing yet
	std::string big(169, 'a');
	big += "\xC3\xBC"; // ü straddles byte 170
	CHECK(truncate_payload(big).size() == 169, "truncate split a UTF-8 sequence: %zu", truncate_payload(big).size());
	CHECK(truncate_payload(euro) == euro, "short message was truncated");

	CHECK(split_payload("").empty(), "empty split not empty");
	CHECK(split_payload("short") == std::vector<std::string>{"short"}, "short split");
	{
		std::string para = std::string(100, 'a') + "\n" + std::string(100, 'b');
		auto parts = split_payload(para);
		CHECK(parts.size() == 2 && parts[0] == std::string(100, 'a') && parts[1] == std::string(100, 'b'),
			"split did not break at newline");
		std::string words = "über";
		while (words.size() < 500)
			words += " word";
		parts = split_payload(words);
		std::string joined;
		bool fits = true, whole_words = true;
		for (size_t i = 0; i < parts.size(); ++i) {
			fits &= !parts[i].empty() && parts[i].size() <= kPayloadMax;
			whole_words &= parts[i].back() != ' ' && parts[i].front() != ' ';
			joined += (i ? " " : "") + parts[i];
		}
		CHECK(parts.size() == 3 && fits && whole_words && joined == words, "word split lost or broke text");
		std::string blob(400, 'x');
		blob[169] = '\xC3';
		blob[170] = '\xBC';
		parts = split_payload(blob);
		CHECK(parts.size() == 3 && parts[0].size() == 169 && parts[0] + parts[1] + parts[2] == blob,
			"hard split wrong: %zu parts, first %zu", parts.size(), parts.empty() ? 0 : parts[0].size());
	}

	for (int r : supported_rates())
		CHECK(Encoder::create(r) && Decoder::create(r), "create failed for %d", r);
	CHECK(!Encoder::create(22050), "22050 accepted");
	CHECK(frames_per_symbol(8000) == 1440, "frames_per_symbol(8000)=%d", frames_per_symbol(8000));

	auto enc = Encoder::create(8000);
	CHECK(!enc->configure(std::string(171, 'x'), "N0CALL"), "171 byte message accepted");
	CHECK(!enc->configure("hi", "BAD-CALL"), "bad call sign accepted");
}

void test_wav() {
	Wav w;
	w.rate = 16000;
	w.channels = 2;
	for (int i = 0; i < 1000; ++i)
		w.samples.push_back(int16_t(i * 37 - 18000));
	std::string err, path = "roundtrip_test.wav";
	CHECK(write_wav(path, w, err), "write: %s", err.c_str());
	Wav r;
	CHECK(read_wav(path, r, err), "read: %s", err.c_str());
	CHECK(r.rate == w.rate && r.channels == w.channels && r.samples == w.samples, "wav round trip mismatch");
	std::remove(path.c_str());
}

}

int main() {
	test_helpers();
	test_wav();

	Channel_ clean;
	for (int rate : supported_rates()) {
		expect_message(rate, text(20), clean, Channel::Mono, 16, "clean");
		expect_message(rate, text(85), clean, Channel::Mono, 16, "clean");
		expect_message(rate, text(128), clean, Channel::Mono, 15, "clean");
		expect_message(rate, text(170), clean, Channel::Mono, 14, "clean");

		auto evs = run(rate, "", "ping1", clean);
		const Event *ping = find(evs, Event::Type::Ping);
		CHECK(ping && ping->call_sign == "PING1", "rate=%d: ping not received", rate);
		CHECK(!find(evs, Event::Type::Received), "rate=%d: ping produced a message", rate);
	}

	// Noisy channel with frequency offset; mode 14 has the least redundancy.
	Channel_ rough;
	rough.snr_db = 8;
	for (int rate : {8000, 48000}) {
		rough.cfo_hz = 37.5;
		rough.seed++;
		expect_message(rate, text(170), rough, Channel::Mono, 14, "noisy+cfo");
		rough.cfo_hz = -61;
		rough.seed++;
		expect_message(rate, text(60), rough, Channel::Mono, 16, "noisy-cfo");
	}

	// A transmission that ends exactly at the end of the input needs flush().
	{
		Channel_ tight;
		tight.lead_s = 0;
		tight.tail_s = 0;
		std::vector<int16_t> tx = encode(8000, "flush me", "N0CALL");
		auto dec = Decoder::create(8000);
		std::vector<Event> evs;
		auto h = [&](const Event &e) { evs.push_back(e); };
		dec->feed(tx.data(), tx.size(), Channel::Mono, h);
		bool before = find(evs, Event::Type::Received);
		dec->flush(Channel::Mono, h);
		const Event *rx = find(evs, Event::Type::Received);
		CHECK(!before && rx && rx->payload == "flush me", "flush did not complete the decode");
	}

	// Channel layouts.
	expect_message(8000, text(50), clean, Channel::Left, 16, "left");
	expect_message(8000, text(50), clean, Channel::Right, 16, "right");
	expect_message(8000, text(50), clean, Channel::Sum, 16, "sum");
	expect_message(8000, text(50), clean, Channel::Analytic, 16, "analytic");

	// A call with a prefix or suffix goes out as its base call.
	for (const char *call : {"VE3/W8MSC", "W8MSC/P"}) {
		auto evs = run(8000, "portable", call, clean, Channel::Mono);
		const Event *rx = find(evs, Event::Type::Received);
		CHECK(rx && rx->payload == "portable" && rx->call_sign == "W8MSC", "%s: received as '%s'", call,
			rx ? rx->call_sign.c_str() : "(nothing)");
	}

	// Fancy header and no leading noise must not disturb decoding.
	{
		EncoderSettings s;
		s.fancy_header = true;
		s.noise_symbols = 0;
		auto evs = run(16000, "fancy", "DL1ABC", clean, Channel::Mono, s);
		const Event *rx = find(evs, Event::Type::Received);
		CHECK(rx && rx->payload == "fancy", "fancy header message not received");
	}

	// Pure noise must not produce messages.
	{
		Channel_ silent;
		silent.snr_db = -1000;
		auto dec = Decoder::create(8000);
		std::mt19937 rng(7);
		std::normal_distribution<double> g(0, 3000);
		std::vector<int16_t> noise(8000 * 10);
		for (auto &s : noise)
			s = int16_t(g(rng));
		int bad = 0;
		dec->feed(noise.data(), noise.size(), Channel::Mono, [&](const Event &e) {
			bad += e.type == Event::Type::Received || e.type == Event::Type::Ping;
		});
		CHECK(bad == 0, "noise decoded as %d messages", bad);
		uint32_t a[kSpectrumWidth * kSpectrumHeight], b[kSpectrogramWidth * kSpectrogramHeight] = {};
		CHECK(dec->spectrum(a, b, 0xff00ff00), "spectrum not ready after 10 s");
	}

	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
