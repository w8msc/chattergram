/*
PTT checks that need no radio interface attached
*/

#include <cstdio>

#include "ptt.hh"

using namespace chattergram;

namespace {

int failures = 0, checks = 0;

#define CHECK(cond) do { \
	++checks; \
	if (!(cond)) { \
		++failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
	} \
} while (0)

}

int main() {
	for (PttMethod m : {PttMethod::None, PttMethod::SerialRts, PttMethod::SerialDtr, PttMethod::Cm108}) {
		PttMethod back = PttMethod::None;
		CHECK(parse_ptt_method(ptt_method_name(m), back) && back == m);
	}
	PttMethod m = PttMethod::Cm108;
	CHECK(!parse_ptt_method("vox", m) && m == PttMethod::Cm108);

	// 100 ms lead and 50 ms tail at 8000 Hz stereo.
	std::vector<int16_t> s(10, 7);
	add_ptt_padding(s, 8000, 2, 100, 50);
	CHECK(s.size() == 1600 + 10 + 800);
	CHECK(s[1599] == 0 && s[1600] == 7 && s[1609] == 7 && s[1610] == 0 && s.back() == 0);
	std::vector<int16_t> t(3, 1);
	add_ptt_padding(t, 48000, 1, 0, -5);
	CHECK(t.size() == 3);

	CHECK(ptt_ports(PttMethod::None).empty());

	Ptt ptt;
	std::string err;
	CHECK(ptt.open(PttMethod::None, "", 3, err) && !ptt.is_open());
	CHECK(!ptt.set(true, err) && !ptt.keyed());

	err.clear();
	CHECK(!ptt.open(PttMethod::SerialRts, "/dev/chattergram-no-such-port", 3, err) && !err.empty());
	CHECK(!ptt.is_open());
	err.clear();
	CHECK(!ptt.open(PttMethod::SerialDtr, "", 3, err) && !err.empty());
	err.clear();
	CHECK(!ptt.open(PttMethod::Cm108, "", 0, err) && !err.empty());
	err.clear();
	CHECK(!ptt.open(PttMethod::Cm108, "", 9, err) && !err.empty());
	err.clear();
	CHECK(!ptt.open(PttMethod::Cm108, "no-such-device", 3, err) && !err.empty());
	// /dev/null opens but is no tty, so it cannot carry RTS/DTR.
	err.clear();
	CHECK(!ptt.open(PttMethod::SerialRts, "/dev/null", 3, err) && !err.empty() && !ptt.is_open());

	std::printf("%d of %d PTT checks passed\n", checks - failures, checks);
	return failures != 0;
}
