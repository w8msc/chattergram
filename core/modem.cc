/*
Platform-neutral facade over the Rattlegram encoder and decoder

The DSP headers in dsp/ are copied verbatim from Rattlegram's
app/src/main/cpp, except for the constellation points getter in decoder.hh
(marked "ChatterGram") that core/rx_diagnostics uses. Like native-lib.cpp
there, this is the only translation unit that includes them.
*/

#include "modem.hh"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <new>

#ifdef NDEBUG
#define assert(expr) do {} while (0)
#else
#include <cassert>
#endif

#include "encoder.hh"
#include "decoder.hh"

namespace chattergram {

namespace {

template<template<int> class T, typename I>
I *instantiate(int rate) {
	switch (rate) {
		case 8000:
			return new(std::nothrow) T<8000>();
		case 16000:
			return new(std::nothrow) T<16000>();
		case 32000:
			return new(std::nothrow) T<32000>();
		case 44100:
			return new(std::nothrow) T<44100>();
		case 48000:
			return new(std::nothrow) T<48000>();
	}
	return nullptr;
}

bool is_space(char c) {
	return static_cast<unsigned char>(c) <= ' ';
}

// Same semantics as Java's String.trim() used by the Android app.
std::string trim(std::string_view s) {
	while (!s.empty() && is_space(s.front()))
		s.remove_prefix(1);
	while (!s.empty() && is_space(s.back()))
		s.remove_suffix(1);
	return std::string(s);
}

}

const std::vector<int> &supported_rates() {
	static const std::vector<int> rates = {8000, 16000, 32000, 44100, 48000};
	return rates;
}

bool rate_supported(int rate) {
	const auto &rates = supported_rates();
	return std::find(rates.begin(), rates.end(), rate) != rates.end();
}

int frames_per_symbol(int rate) {
	int symbol_length = (1280 * rate) / 8000;
	int guard_length = symbol_length / 8;
	return symbol_length + guard_length;
}

namespace {

bool alnum(char c) {
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// The base call of a call with a slash: the longest part with a digit, or
// the longest part when none has one; the earlier part on a tie.
std::string_view base_call(std::string_view call_sign) {
	std::string_view best;
	bool best_digit = false;
	size_t p = 0;
	while (p <= call_sign.size()) {
		size_t slash = std::min(call_sign.find('/', p), call_sign.size());
		std::string_view part = call_sign.substr(p, slash - p);
		bool digit = part.find_first_of("0123456789") != std::string_view::npos;
		if ((digit && !best_digit) || (digit == best_digit && part.size() > best.size())) {
			best = part;
			best_digit = digit;
		}
		p = slash + 1;
	}
	return best;
}

}

std::string validate_call_sign(std::string_view call_sign) {
	if (call_sign.empty())
		return "call sign is empty";
	if (call_sign.size() > kStationCallMax)
		return "call sign is longer than 15 characters";
	bool any = false, slash = false, space = false;
	for (char c : call_sign) {
		if (!alnum(c) && c != ' ' && c != '/')
			return "call sign may only contain A-Z, 0-9, spaces and /";
		any |= alnum(c);
		slash |= c == '/';
		space |= c == ' ';
	}
	if (!any)
		return "call sign must contain at least one letter or digit";
	if (!slash) {
		if (call_sign.size() > kCallSignMax)
			return "call sign is longer than 9 characters";
		return {};
	}
	if (space)
		return "a call sign with / may not contain spaces";
	if (call_sign.front() == '/' || call_sign.back() == '/' || call_sign.find("//") != std::string_view::npos)
		return "call sign has an empty part around /";
	if (base_call(call_sign).size() > kCallSignMax)
		return "the call sign part is longer than 9 characters";
	return {};
}

std::string header_call_sign(std::string_view call_sign) {
	if (!validate_call_sign(call_sign).empty())
		return {};
	return std::string(call_sign.find('/') == std::string_view::npos ? call_sign : base_call(call_sign));
}

bool same_station(std::string_view a, std::string_view b) {
	std::string x = header_call_sign(a), y = header_call_sign(b);
	if (x.empty() || x.size() != y.size())
		return false;
	for (size_t i = 0; i < x.size(); ++i)
		if (std::toupper(static_cast<unsigned char>(x[i])) != std::toupper(static_cast<unsigned char>(y[i])))
			return false;
	return true;
}

std::string_view truncate_payload(std::string_view message) {
	if (message.size() <= kPayloadMax)
		return message;
	size_t len = kPayloadMax;
	// Back up over continuation bytes so we cut at a code point boundary.
	while (len > 0 && (static_cast<unsigned char>(message[len]) & 0xC0) == 0x80)
		--len;
	return message.substr(0, len);
}

std::vector<std::string> split_payload(std::string_view message) {
	std::vector<std::string> out;
	while (!message.empty()) {
		std::string_view head = truncate_payload(message);
		if (head.size() == message.size()) {
			out.emplace_back(head);
			break;
		}
		size_t cut = head.rfind('\n');
		if (cut == std::string_view::npos || cut == 0)
			cut = head.rfind(' ');
		if (cut == std::string_view::npos || cut == 0) {
			// One long word: hard break at the code point boundary.
			out.emplace_back(head);
			message.remove_prefix(head.size());
			continue;
		}
		out.emplace_back(head.substr(0, cut));
		message.remove_prefix(cut + 1);
	}
	return out;
}

// Encoder

struct Encoder::Impl {
	std::unique_ptr<EncoderInterface> core;
};

Encoder::Encoder(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}

Encoder::~Encoder() = default;

std::unique_ptr<Encoder> Encoder::create(int rate) {
	std::unique_ptr<EncoderInterface> core(instantiate<::Encoder, EncoderInterface>(rate));
	if (!core)
		return nullptr;
	auto impl = std::unique_ptr<Impl>(new(std::nothrow) Impl{std::move(core)});
	if (!impl)
		return nullptr;
	return std::unique_ptr<Encoder>(new(std::nothrow) Encoder(std::move(impl)));
}

int Encoder::rate() const {
	return impl->core->rate();
}

int Encoder::frames_per_symbol() const {
	return chattergram::frames_per_symbol(rate());
}

bool Encoder::configure(std::string_view message, std::string_view call_sign, const EncoderSettings &settings) {
	// W8MSC/P goes out as W8MSC: the header has no room for a slash.
	const std::string header = header_call_sign(call_sign);
	if (header.empty())
		return false;
	if (message.size() > kPayloadMax)
		return false;
	// The core scans for a terminating NUL and reads a full kPayloadMax
	// bytes, so hand it a zero padded copy.
	uint8_t payload[kPayloadMax] = {0};
	std::memcpy(payload, message.data(), message.size());
	int8_t call[kCallSignMax + 1] = {0};
	std::memcpy(call, header.data(), header.size());
	impl->core->configure(payload, call, settings.carrier_frequency, settings.noise_symbols, settings.fancy_header);
	return true;
}

bool Encoder::produce(int16_t *samples, Channel channel) {
	return impl->core->produce(samples, static_cast<int>(channel));
}

std::vector<int16_t> encode(int rate, std::string_view message, std::string_view call_sign,
	const EncoderSettings &settings, Channel channel) {
	if (channel == Channel::Sum)
		return {};
	auto encoder = Encoder::create(rate);
	if (!encoder || !encoder->configure(message, call_sign, settings))
		return {};
	size_t symbol = encoder->frames_per_symbol() * channel_count(channel);
	std::vector<int16_t> out;
	std::vector<int16_t> buf(symbol);
	while (encoder->produce(buf.data(), channel))
		out.insert(out.end(), buf.begin(), buf.end());
	return out;
}

// Decoder

const char *to_string(Event::Type type) {
	switch (type) {
		case Event::Type::Sync:
			return "sync";
		case Event::Type::Received:
			return "received";
		case Event::Type::DecodeFailed:
			return "decode-failed";
		case Event::Type::Ping:
			return "ping";
		case Event::Type::Unsupported:
			return "unsupported";
		case Event::Type::PreambleFail:
			return "preamble-fail";
		case Event::Type::HeapError:
			return "heap-error";
		case Event::Type::AudioSaved:
			return "audio-saved";
	}
	return "unknown";
}

struct Decoder::Impl {
	std::unique_ptr<DecoderInterface> core;
	int rate;
	// The Android app feeds the core in 20 ms chunks; the core requires
	// chunks of at most one extended symbol, so we keep the same cadence.
	int chunk_frames;
	bool ready = false;
	uint64_t symbols = 0;
	Event staged;
	InputMeter meter;
	std::unique_ptr<RxCapture> capture;  // made for the channel count fed
	int capture_channels = 0;
	std::string capture_dir;
	Recording capture_mode = Recording::Off;
	RecordingLimits capture_limits;
	std::vector<float> pre_points = std::vector<float>(2 * 255);
	std::vector<float> pay_points = std::vector<float>(2 * 4 * 256);

	Impl(std::unique_ptr<DecoderInterface> core, int rate)
		: core(std::move(core)), rate(rate), chunk_frames(rate / 50), meter(rate) {}

	// Signal quality and input level of what was just decoded.
	void diagnose(Event &ev, bool payload) {
		core->points(pre_points.data(), pay_points.data());
		analyze_points(pre_points.data(), pay_points.data(), payload, ev.mode, ev.cfo, rate, ev.diag);
		// The transmission and the decoder's look-ahead: about 10 symbols.
		meter.measure(size_t(10) * frames_per_symbol(rate), ev.diag);
	}

	// A preamble went by: the transmission started shortly before.
	void started() {
		if (capture)
			capture->mark_start();
	}

	// A reception is over: record it (RxCapture decides whether).
	void ended(const Event &ev, bool failed) {
		if (capture)
			capture->trigger(failed, ev.call_sign, ev.cfo);
	}

	void saved(const EventHandler &on_event, bool now) {
		if (!capture)
			return;
		std::string err;
		RxCapture::Saved saved;
		if (!capture->poll(saved, err, now))
			return;
		Event ev{};
		ev.type = Event::Type::AudioSaved;
		ev.payload = saved.path;
		ev.failed = saved.failed;
		on_event(ev);
	}

	void stage(Event::Type type) {
		float cfo = 0;
		int32_t mode = 0;
		uint8_t call[kCallSignMax + 1] = {0};
		core->staged(&cfo, &mode, call);
		staged = Event{};
		staged.type = type;
		staged.call_sign = trim(std::string_view(reinterpret_cast<char *>(call), kCallSignMax));
		staged.mode = mode;
		staged.cfo = cfo;
	}

	void chunk(const int16_t *samples, int frames, Channel channel, const EventHandler &on_event) {
		if (!core->feed(samples, frames, static_cast<int>(channel)))
			return;
		ready = true;
		++symbols;
		int status = core->process();
		switch (status) {
			case STATUS_OKAY:
				break;
			case STATUS_FAIL: {
				// Only the frequency of what correlated is meaningful. Not
				// through stage(): a payload may still be decoding.
				Event ev{};
				ev.type = Event::Type::PreambleFail;
				int32_t mode = 0;
				uint8_t call[kCallSignMax + 1] = {0};
				core->staged(&ev.cfo, &mode, call);
				diagnose(ev, false);
				started();
				ended(ev, true);
				on_event(ev);
				break;
			}
			case STATUS_NOPE:
				stage(Event::Type::Unsupported);
				started();
				ended(staged, false);
				on_event(staged);
				break;
			case STATUS_PING:
				stage(Event::Type::Ping);
				started();
				ended(staged, false);
				on_event(staged);
				break;
			case STATUS_SYNC:
				stage(Event::Type::Sync);
				started();
				on_event(staged);
				break;
			case STATUS_HEAP: {
				Event ev{};
				ev.type = Event::Type::HeapError;
				on_event(ev);
				break;
			}
			case STATUS_DONE: {
				uint8_t payload[kPayloadMax];
				int result = core->fetch(payload);
				Event ev = staged;
				diagnose(ev, true);
				if (result < 0) {
					ev.type = Event::Type::DecodeFailed;
					ended(ev, true);
				} else {
					ev.type = Event::Type::Received;
					ev.flipped_bits = result;
					size_t len = kPayloadMax;
					while (len > 0 && payload[len - 1] == 0)
						--len;
					ev.payload.assign(reinterpret_cast<char *>(payload), len);
					ended(ev, false);
				}
				on_event(ev);
				break;
			}
		}
	}
};

Decoder::Decoder(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}

Decoder::~Decoder() = default;

std::unique_ptr<Decoder> Decoder::create(int rate) {
	std::unique_ptr<DecoderInterface> core(instantiate<::Decoder, DecoderInterface>(rate));
	if (!core)
		return nullptr;
	auto impl = std::unique_ptr<Impl>(new(std::nothrow) Impl(std::move(core), rate));
	if (!impl)
		return nullptr;
	return std::unique_ptr<Decoder>(new(std::nothrow) Decoder(std::move(impl)));
}

int Decoder::rate() const {
	return impl->rate;
}

void Decoder::feed(const int16_t *samples, size_t frames, Channel channel, const EventHandler &on_event) {
	int stride = channel_count(channel);
	if (impl->capture_mode != Recording::Off && (!impl->capture || impl->capture_channels != stride)) {
		impl->capture.reset(new(std::nothrow) RxCapture(impl->rate, stride));
		impl->capture_channels = stride;
		if (impl->capture)
			impl->capture->set(impl->capture_dir, impl->capture_mode, impl->capture_limits);
	}
	while (frames > 0) {
		int n = static_cast<int>(std::min<size_t>(frames, impl->chunk_frames));
		// Chunk by chunk, so that an event's level covers the audio up to
		// it even when a whole file is fed at once.
		impl->meter.feed(samples, n, channel);
		if (impl->capture)
			impl->capture->feed(samples, n);
		impl->chunk(samples, n, channel, on_event);
		impl->saved(on_event, false);
		samples += n * stride;
		frames -= n;
	}
}

InputLevel Decoder::input_level() const {
	return impl->meter.level();
}

void Decoder::set_recording(const std::string &dir, Recording mode, RecordingLimits limits) {
	impl->capture_dir = dir;
	impl->capture_limits = limits;
	impl->capture_mode = dir.empty() ? Recording::Off : mode;
	if (impl->capture_mode == Recording::Off)
		impl->capture.reset();
	else if (impl->capture)
		impl->capture->set(dir, impl->capture_mode, limits);
}

uint64_t Decoder::symbols() const {
	return impl->symbols;
}

void Decoder::flush(Channel channel, const EventHandler &on_event) {
	// The decoder lags the input by its 4 symbol buffer; one extra for margin.
	size_t frames = 5 * frames_per_symbol(impl->rate);
	std::vector<int16_t> silence(frames * channel_count(channel), 0);
	feed(silence.data(), frames, channel, on_event);
	impl->saved(on_event, true);
}

bool Decoder::spectrum(uint32_t *spectrum_pixels, uint32_t *spectrogram_pixels, uint32_t tint) {
	if (!impl->ready)
		return false;
	impl->core->spectrum(spectrum_pixels, spectrogram_pixels, static_cast<int>(tint));
	return true;
}

}
