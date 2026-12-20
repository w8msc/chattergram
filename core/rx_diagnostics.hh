/*
Why a transmission did (not) decode: signal quality, input level, and a
recording of failed receptions

The decoder (dsp/decoder.hh) keeps the constellation points it decided
on; from them we estimate the signal-to-noise ratio per payload symbol
(how it changed over time) and per slice of the audio band (whether the
radio's filters cut part of the signal). The input meter adds what the
sound card delivered: level, clipping and the noise floor between
transmissions. Both the desktop and the Android app show the same text,
made here.
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace chattergram {

enum class Channel : int;
struct Event;

constexpr int kDiagSymbols = 4;  // payload symbols of one transmission
constexpr int kDiagBands = 8;    // slices of the signal's audio band

struct Diagnostics {
	bool has_preamble = false;  // preamble points analyzed
	bool has_payload = false;   // payload points analyzed
	bool has_level = false;     // input level filled in

	// Signal-to-noise ratio in a 2500 Hz bandwidth, in dB, estimated from
	// the decoded points (calibrated against white noise). Distortion counts
	// as noise.
	float preamble_snr_db = 0;
	float payload_snr_db = 0;
	float symbol_snr_db[kDiagSymbols] = {};
	// The quality in each slice of the signal's band, lowest first; band i
	// spans band_low_hz + i * band_width_hz (from the payload, or from the
	// preamble when there is no payload).
	float band_snr_db[kDiagBands] = {};
	float band_low_hz = 0;
	float band_width_hz = 0;
	// Roughly the SNR the mode needs to decode (0 if unknown).
	float needed_snr_db = 0;

	// Input during the transmission, in dB relative to full scale.
	float peak_dbfs = -120;
	float signal_rms_dbfs = -120;
	// The quietest input of the last seconds: the noise between transmissions.
	float noise_rms_dbfs = -120;
	float clipped_percent = 0;
};

// Fills the quality fields from the points (as DecoderInterface::points()
// gives them). payload: also analyze the payload. center_hz: the signal's
// center frequency (the event's cfo).
void analyze_points(const float *preamble, const float *payload, bool with_payload, int mode,
	float center_hz, int rate, Diagnostics &d);

// One line of measurements, e.g. "SNR 3.1 dB (needs about 6) · peak -0.1
// dBFS, 2.3% clipped · 18 dB above noise". Empty if nothing was measured.
std::string diagnosis_summary(const Event &ev);

// Likely causes, most likely first, each one sentence for the operator.
// Empty for a good reception.
std::vector<std::string> diagnosis_hints(const Event &ev);

// Summary and hints, one per line.
std::string diagnosis_text(const Event &ev);

struct InputLevel {
	float peak_dbfs = -120;  // highest sample of the last 100 ms
	float rms_dbfs = -120;   // average level of the last 100 ms
	bool clipping = false;   // a sample reached full scale in the last second
};

// Level statistics of the input, in 20 ms blocks over the last 10 s.
class InputMeter {
public:
	explicit InputMeter(int rate);

	void feed(const int16_t *samples, size_t frames, Channel channel);

	InputLevel level() const;

	// Fills the level fields of d for the last `frames` frames.
	void measure(size_t frames, Diagnostics &d) const;

private:
	struct Block {
		float peak = 0;      // 0..1
		float sum_sq = 0;    // of samples in 0..1
		int frames = 0;
		int clipped = 0;
	};

	int rate;
	int block_frames;
	size_t max_blocks;
	Block current;
	std::deque<Block> blocks;
};

// Which receptions are recorded to WAV files.
enum class Recording { Off, Failed, All };

// How many recordings the folder keeps: the oldest go first once either
// limit is reached.
struct RecordingLimits {
	int max_files = 200;
	int max_megabytes = 100;
};

// Keeps the last seconds of input. After a reception (every one, or the
// failed ones), once a little more has arrived, writes the transmission
// to a WAV file in the chosen folder: trimmed to the transmission and half
// a second around it, at 8 kHz when the signal fits (the decoder decodes
// those as well).
class RxCapture {
public:
	RxCapture(int rate, int channels);

	void set(const std::string &dir, Recording mode, RecordingLimits limits = {});

	void feed(const int16_t *samples, size_t frames);

	// A preamble just went by (sync, ping or preamble failure): the
	// transmission started a few symbols before.
	void mark_start();

	// A reception ended. center_hz: the signal's center frequency.
	void trigger(bool failed, const std::string &call_sign, float center_hz);

	struct Saved {
		std::string path;
		bool failed = false;
	};

	// After feed(): writes a recording that is due (or any pending one, with
	// now). Returns true with out filled; false if none was due or writing
	// failed (then error is set).
	bool poll(Saved &out, std::string &error, bool now = false);

private:
	// The ring's frames from `from` frames ago to now, as a mono or stereo
	// buffer.
	std::vector<int16_t> recent(size_t frames) const;

	// Where the signal before mark rose out of the noise, in frames ago.
	size_t onset(size_t mark_ago, size_t limit) const;

	int rate;
	int channels;
	size_t capacity;  // samples
	std::vector<int16_t> ring;
	size_t head = 0;
	size_t filled = 0;  // samples
	uint64_t total = 0; // frames ever fed
	std::string folder;
	Recording mode = Recording::Off;
	RecordingLimits limits;
	bool pending = false;
	bool pending_failed = false;
	size_t wait = 0;            // frames still to arrive
	uint64_t start_mark = 0;    // total at the last mark_start()
	bool marked = false;
	uint64_t pending_start = 0; // total at the preamble of the pending one
	std::string call;
	float center = 0;
};
}
