/*
Audio input and output on top of miniaudio

Capture runs continuously and pushes samples into a lock-free ring buffer
that a non-real-time thread drains with read_capture(). Playback is opened
per transmission and plays a pre-rendered buffer. Neither audio callback
allocates, locks or calls into Qt.

Not thread-safe: apart from the callbacks miniaudio runs internally, call
every method from the same thread.
*/

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace chattergram {

struct AudioDevice {
	std::string name;
	bool is_default = false;
};

class AudioEngine {
public:
	AudioEngine();

	~AudioEngine();

	AudioEngine(const AudioEngine &) = delete;

	AudioEngine &operator=(const AudioEngine &) = delete;

	// Must succeed before anything else is used.
	bool init(std::string &error);

	// Name of the backend in use, e.g. "Core Audio" or "PulseAudio".
	std::string backend() const;

	std::vector<AudioDevice> capture_devices();

	std::vector<AudioDevice> playback_devices();

	// True if the device can be opened now: an empty name (the system
	// default) or a device of that name in the current list.
	bool device_present(bool capture, const std::string &name);

	// An empty device name selects the system default. A named device that
	// is missing is an error: a radio interface must never be silently
	// replaced by the computer's own microphone or speakers.
	bool start_capture(const std::string &device, int rate, int channels, std::string &error, std::string &note);

	void stop_capture();

	bool capturing() const;

	// Non-blocking. Returns frames copied into `out` (at most max_frames).
	size_t read_capture(int16_t *out, size_t max_frames);

	// Discards everything captured so far.
	void drain_capture();

	// Frames dropped because the reader fell behind.
	uint64_t capture_overruns() const;

	// Frames delivered by the input so far. When this stops growing the
	// device has stalled or gone (unplugged, or not resumed after sleep).
	uint64_t captured_frames() const;

	// Like start_capture(), a named device that is missing is an error.
	bool play(std::vector<int16_t> samples, const std::string &device, int rate, int channels, std::string &error, std::string &note);

	// True once the whole buffer has been handed to the device.
	bool playback_finished() const;

	bool playing() const;

	void stop_playback();

	struct Impl;

private:
	std::unique_ptr<Impl> impl;
};

}
