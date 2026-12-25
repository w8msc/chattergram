#include "call_alert.hh"
#include "modem.hh"

#include <cctype>
#include <algorithm>
#include <cmath>
#include <string>

namespace chattergram {

namespace {

std::string upper(std::string_view s) {
	std::string r(s);
	for (char &c : r)
		c = char(std::toupper(static_cast<unsigned char>(c)));
	return r;
}

// Letters, digits and '/' make up a call sign token. '_' and non-ASCII
// (UTF-8) characters also join a word, so "W8MSC_X" is not the call;
// spaces and other punctuation separate tokens.
bool word_char(char c) {
	unsigned char u = static_cast<unsigned char>(c);
	return u >= 0x80 || std::isalnum(u) || c == '/' || c == '_';
}

}

bool message_names_call(std::string_view text, std::string_view call) {
	// Your own W8MSC/P is named by plain W8MSC as well as its variants.
	const std::string want = upper(call.find('/') == std::string_view::npos ? std::string(call) : header_call_sign(call));
	if (want.empty())
		return false;
	size_t i = 0;
	while (i < text.size()) {
		while (i < text.size() && !word_char(text[i]))
			++i;
		size_t start = i;
		while (i < text.size() && word_char(text[i]))
			++i;
		if (start == i)
			continue;
		const std::string token = upper(text.substr(start, i - start));
		if (token == want)
			return true;
		// W8MSC/P, VE3/W8MSC, VE3/W8MSC/M: one of the parts is the call.
		size_t p = 0;
		while (p <= token.size()) {
			size_t slash = token.find('/', p);
			if (slash == std::string::npos)
				slash = token.size();
			if (token.compare(p, slash - p, want) == 0 && slash - p == want.size())
				return true;
			p = slash + 1;
		}
	}
	return false;
}

std::vector<int16_t> call_alert_sound(int rate, int channels) {
	if (rate <= 0 || channels <= 0)
		return {};
	// Two soft bell notes, E6 then C6, each fading out.
	struct Note {
		double start, freq;
	};
	const Note notes[] = {{0.0, 1318.5}, {0.15, 1046.5}};
	const double length = 0.6, decay = 0.12, attack = 0.005, peak = 0.33 * 32767;
	const double pi = 3.14159265358979323846;
	const size_t frames = size_t(length * rate);
	std::vector<int16_t> out(frames * size_t(channels));
	for (size_t n = 0; n < frames; ++n) {
		double t = double(n) / rate, v = 0;
		for (const Note &note : notes) {
			double u = t - note.start;
			if (u < 0)
				continue;
			double env = std::exp(-u / decay) * std::min(1.0, u / attack);
			// A quiet octave overtone makes it sound like a bell, not a beep.
			v += env * (0.8 * std::sin(2 * pi * note.freq * u) + 0.2 * std::sin(4 * pi * note.freq * u));
		}
		// Fade the last 20 ms so the end doesn't click.
		double tail = (length - t) / 0.02;
		if (tail < 1)
			v *= tail;
		int16_t s = int16_t(std::lround(std::max(-1.0, std::min(1.0, v * 0.6)) * peak));
		for (int c = 0; c < channels; ++c)
			out[n * size_t(channels) + size_t(c)] = s;
	}
	return out;
}

}
