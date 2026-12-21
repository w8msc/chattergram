/*
Platform-neutral facade over the Rattlegram encoder and decoder

This header deliberately does not include any of the DSP headers, so that
only modem.cc is compiled with the aggressive flags the core expects
(-ffast-math, -fno-exceptions, -fno-rtti) and the rest of the desktop code
is free to use ordinary C++.
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "rx_diagnostics.hh"

namespace chattergram {

// Largest payload a single transmission can carry, in bytes.
constexpr int kPayloadMax = 170;
// Longest call sign that fits into the 55 bit base37 field.
constexpr int kCallSignMax = 9;
// Longest call sign accepted as typed, with a prefix or suffix such as
// VE3/W8MSC/QRP; only the base call goes into the header (header_call_sign).
constexpr int kStationCallMax = 15;

constexpr int kSpectrumWidth = 360;
constexpr int kSpectrumHeight = 128;
constexpr int kSpectrogramWidth = 360;
constexpr int kSpectrogramHeight = 128;

// Same values as the Android app and the C++ core use.
enum class Channel : int {
	Mono = 0,     // single channel
	Left = 1,     // stereo, first channel only
	Right = 2,    // stereo, second channel only
	Sum = 3,      // stereo, both channels summed (decoder only)
	Analytic = 4, // stereo, I/Q (real on first, imaginary on second)
};

inline int channel_count(Channel c) {
	return c == Channel::Mono ? 1 : 2;
}

const std::vector<int> &supported_rates();

bool rate_supported(int rate);

// Frames produced by one Encoder::produce() call at the given rate.
int frames_per_symbol(int rate);

// Returns an empty string when the call sign can be used, otherwise a
// human readable reason why not. Valid: 1..15 chars of [0-9A-Za-z /], not
// all spaces. A call with a slash (W8MSC/P, VE3/W8MSC, KH6/W1AW/P) has
// no spaces or empty parts, and its base call fits the header: at most 9.
std::string validate_call_sign(std::string_view call_sign);

// What goes into the transmission header, which holds only [0-9A-Z ] and
// at most 9 characters: the call itself when it has no slash, otherwise
// its base call, the longest part with a digit (W8MSC for W8MSC/P and
// VE3/W8MSC; the earlier part on a tie). Empty if the call is invalid.
std::string header_call_sign(std::string_view call_sign);

// True if both calls name the same station as the header would show it:
// W8MSC, w8msc, W8MSC/P and VE3/W8MSC all match. False if either is
// invalid or empty.
bool same_station(std::string_view a, std::string_view b);

// Returns the longest prefix of message that fits into kPayloadMax bytes
// without splitting a UTF-8 sequence.
std::string_view truncate_payload(std::string_view message);

// Splits text that is too long for one transmission into pieces of at most
// kPayloadMax bytes, preferring to break after a newline, then at a space,
// and never inside a UTF-8 sequence. The separator at a break is dropped.
// Returns no pieces for empty input.
std::vector<std::string> split_payload(std::string_view message);

struct EncoderSettings {
	int carrier_frequency = 1500;
	// Leading noise in symbols: 0, 1, 3, 6, 11 or 22 (~0, 1/4, 1/2, 1, 2, 4 s)
	int noise_symbols = 6;
	bool fancy_header = false;
};

class Encoder {
public:
	// Returns nullptr if the rate is unsupported or allocation fails.
	static std::unique_ptr<Encoder> create(int rate);

	~Encoder();

	int rate() const;

	int frames_per_symbol() const;

	// An empty message transmits a ping. The header carries
	// header_call_sign(call_sign), so W8MSC/P goes out as W8MSC. Returns
	// false (and does not configure) if the call sign is invalid or the
	// message is too long.
	bool configure(std::string_view message, std::string_view call_sign, const EncoderSettings &settings = {});

	// Writes frames_per_symbol() * channel_count(channel) samples.
	// Returns false once the transmission is over (buffer then holds silence).
	bool produce(int16_t *samples, Channel channel);

private:
	struct Impl;

	explicit Encoder(std::unique_ptr<Impl> impl);

	std::unique_ptr<Impl> impl;
};

// Convenience: render a whole transmission into an interleaved buffer.
// Returns an empty vector on invalid input.
std::vector<int16_t> encode(int rate, std::string_view message, std::string_view call_sign,
	const EncoderSettings &settings = {}, Channel channel = Channel::Mono);

struct Event {
	enum class Type {
		Sync,         // preamble decoded, payload follows
		Received,     // payload decoded
		DecodeFailed, // preamble was fine, payload did not decode
		Ping,         // preamble only transmission
		Unsupported,  // preamble decoded with an unknown mode or bad call sign
		PreambleFail, // something correlated, but preamble did not decode
		HeapError,
		AudioSaved,   // a reception was recorded: payload holds the WAV's path
	};
	Type type;
	std::string call_sign;   // trimmed, empty for PreambleFail/HeapError
	int mode = 0;            // operation mode from the preamble
	float cfo = 0;           // detected carrier frequency in Hz (nominal carrier + offset)
	std::string payload;     // raw bytes (normally UTF-8), trailing NULs removed
	int flipped_bits = 0;    // only for Received
	bool failed = false;     // AudioSaved: the recording is of a failed reception
	// Why it did (not) decode, for Received, DecodeFailed and PreambleFail;
	// see diagnosis_text().
	Diagnostics diag;
};

const char *to_string(Event::Type type);

class Decoder {
public:
	using EventHandler = std::function<void(const Event &)>;

	static std::unique_ptr<Decoder> create(int rate);

	~Decoder();

	int rate() const;

	// Feed any number of interleaved frames; events are delivered
	// synchronously through the handler. Not real-time safe: call from a
	// worker thread, never from inside an audio callback.
	void feed(const int16_t *samples, size_t frames, Channel channel, const EventHandler &on_event);

	// Feeds enough silence to push a transmission that ended right at the
	// end of the input through the decoder. Use at end of file or when
	// audio input stops.
	void flush(Channel channel, const EventHandler &on_event);

	// Number of symbol periods processed so far. The spectrum advances by
	// one step per symbol, so refresh spectrum displays when this changes.
	uint64_t symbols() const;

	// The input level of the last 100 ms, for a level meter.
	InputLevel input_level() const;

	// Records receptions (all, or the failed ones: PreambleFail,
	// DecodeFailed) to WAV files in dir, each announced by an AudioSaved
	// event; see RxCapture. An empty dir or Recording::Off turns it off.
	void set_recording(const std::string &dir, Recording mode, RecordingLimits limits = {});

	// Fills kSpectrumWidth*kSpectrumHeight and kSpectrogramWidth*kSpectrogramHeight
	// ARGB32 pixel buffers. The spectrogram scrolls, so keep passing the same
	// buffer. Returns false until enough audio has been fed.
	bool spectrum(uint32_t *spectrum_pixels, uint32_t *spectrogram_pixels, uint32_t tint = 0xffffffff);

private:
	struct Impl;

	explicit Decoder(std::unique_ptr<Impl> impl);

	std::unique_ptr<Impl> impl;
};

}
