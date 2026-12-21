/*
Checks for the call-sign alert
*/

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "call_alert.hh"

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

}

int main() {
	for (const char *t : {"W8MSC de W1TEST", "w8msc: 73", "W1TEST de W8MSC, grid EN82", "W8MSC/P", "W8MSC/M de W1TEST",
			 "VE3/W8MSC", "VE3/W8MSC/M", "(W8MSC)", "hi W8MSC!", "W8MSC"})
		CHECK(message_names_call(t, "W8MSC"), "missed: '%s'", t);
	for (const char *t : {"KW8MSC de W1TEST", "W8MSCX", "W8MS", "W1TEST de K1ABC", "", "W8MSC_X", "W8MSC\xc3\xa9"})
		CHECK(!message_names_call(t, "W8MSC"), "false alarm: '%s'", t);
	CHECK(message_names_call("hello w8msc", "w8msc"), "lower-case call");
	CHECK(!message_names_call("anything", ""), "empty call matched");
	CHECK(message_names_call("W8MSC de W1TEST", "W8MSC/P") && message_names_call("ve3/w8msc 73", "W8MSC/P"),
		"own portable call not matched by its base call");
	CHECK(!message_names_call("KW8MSC de W1TEST", "W8MSC/P"), "portable call matched a longer call");

	std::vector<int16_t> mono = call_alert_sound(48000, 1);
	CHECK(mono.size() == size_t(0.6 * 48000), "mono length %zu", mono.size());
	int peak = 0;
	for (int16_t s : mono)
		peak = std::max(peak, std::abs(int(s)));
	CHECK(peak > 3000 && peak <= 11000, "peak %d", peak);
	CHECK(std::abs(int(mono.back())) < 100 && mono.front() == 0, "ends click: %d %d", mono.front(), mono.back());
	std::vector<int16_t> stereo = call_alert_sound(8000, 2);
	CHECK(stereo.size() == size_t(0.6 * 8000) * 2 && stereo[200] == stereo[201], "stereo");
	CHECK(call_alert_sound(0, 1).empty(), "bad rate");

	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
