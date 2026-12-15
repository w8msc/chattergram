/*
Checks for the screenshot demo scene: mock call signs only, valid fields
*/

#include <cmath>
#include <cstdio>
#include <string>

#include "adif.hh"
#include "band_plans.hh"
#include "demo.hh"
#include "modem.hh"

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

// A US prefix (K, N, W), one digit and a four-letter suffix: a format the
// FCC never issues, so the call can't be a real station's.
bool mock_call(const std::string &c) {
	if (c.size() != 6 || (c[0] != 'K' && c[0] != 'N' && c[0] != 'W') || c[1] < '0' || c[1] > '9')
		return false;
	for (size_t i = 2; i < 6; ++i)
		if (c[i] < 'A' || c[i] > 'Z')
			return false;
	return true;
}

bool is_preset(const DemoScene &s) {
	const BandPresets *b = band_presets(BandPlan::US, s.band);
	if (!b)
		return false;
	for (const auto *list : {&b->fm, &b->usb})
		for (const FrequencyPreset &p : *list)
			if (std::fabs(p.mhz - s.freq_mhz) < 1e-6)
				return true;
	return false;
}

}

int main() {
	const DemoScene &s = demo_scene();
	CHECK(mock_call(s.my_call), "my call %s", s.my_call.c_str());
	CHECK(mock_call(s.other_call), "other call %s", s.other_call.c_str());
	CHECK(valid_gridsquare(s.my_grid) && s.my_grid.size() >= 4, "my grid %s", s.my_grid.c_str());
	CHECK(valid_gridsquare(s.other_grid), "other grid %s", s.other_grid.c_str());
	CHECK(adif_band(s.freq_mhz) == s.band, "%.3f MHz is not in %s", s.freq_mhz, s.band.c_str());
	CHECK(is_preset(s), "%.3f MHz is not a US preset", s.freq_mhz);
	CHECK(s.draft.size() <= size_t(kPayloadMax), "draft too long");
	CHECK(!s.messages.empty(), "no messages");

	int last = 1 << 30;
	for (const DemoMessage &m : s.messages) {
		CHECK(mock_call(m.call), "message call %s", m.call.c_str());
		CHECK(validate_call_sign(m.call).empty(), "invalid call %s", m.call.c_str());
		CHECK(m.text.size() <= size_t(kPayloadMax), "message too long: %s", m.text.c_str());
		CHECK((m.kind == DemoMessage::Kind::Info) == m.text.empty(), "info lines have no text: %s", m.info.c_str());
		CHECK(m.seconds_ago < last && m.seconds_ago >= 0, "not oldest first: %d", m.seconds_ago);
		CHECK(m.text.find('\t') == std::string::npos && m.text.find('\n') == std::string::npos,
			"tab or newline in %s", m.text.c_str());
		if (m.kind == DemoMessage::Kind::Sent)
			CHECK(m.call == s.my_call, "sent by %s", m.call.c_str());
		last = m.seconds_ago;
	}

	if (failures)
		std::fprintf(stderr, "%d of %d checks failed\n", failures, checks);
	else
		std::printf("%d checks passed\n", checks);
	return failures ? 1 : 0;
}
