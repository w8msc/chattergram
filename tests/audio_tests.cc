/*
Audio device handling: a missing named device is an error, never silently
replaced by the system default (the computer's own microphone or speakers).
*/

#include <cstdio>
#include <string>
#include <vector>

#include "audio_engine.hh"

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

const char *const kMissing = "ChatterGram test: no such device";

}

int main() {
	AudioEngine audio;
	std::string err, note;
	if (!audio.init(err)) {
		std::printf("no audio backend (%s), skipped\n", err.c_str());
		return 0;
	}
	CHECK(audio.device_present(true, "") && audio.device_present(false, ""), "system default not present");
	CHECK(!audio.device_present(true, kMissing) && !audio.device_present(false, kMissing), "missing device present");
	for (const AudioDevice &d : audio.capture_devices())
		CHECK(audio.device_present(true, d.name), "listed input not present: %s", d.name.c_str());

	err.clear();
	CHECK(!audio.start_capture(kMissing, 48000, 1, err, note), "missing input opened (fell back?)");
	CHECK(err.find("not connected") != std::string::npos && !audio.capturing(), "error: '%s'", err.c_str());

	err.clear();
	CHECK(!audio.play(std::vector<int16_t>(4800), kMissing, 48000, 1, err, note), "missing output opened (fell back?)");
	CHECK(err.find("not connected") != std::string::npos && !audio.playing(), "error: '%s'", err.c_str());
	CHECK(audio.captured_frames() == 0, "frames counted without capture");

	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
