/*
Audio input and output on top of miniaudio
*/

#include "audio_engine.hh"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "miniaudio.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

namespace chattergram {

struct AudioEngine::Impl {
	ma_context context;
	bool context_ok = false;

	ma_device capture;
	bool capture_ok = false;
	ma_pcm_rb ring;
	bool ring_ok = false;
	int capture_channels = 1;
	std::atomic<uint64_t> overruns{0};

	ma_device playback;
	bool playback_ok = false;
	std::vector<int16_t> tx;
	int playback_channels = 1;
	// Written by the playback callback only, read by the owner thread.
	std::atomic<uint64_t> frames_in{0};
	std::atomic<size_t> tx_pos{0};
	std::atomic<bool> tx_done{false};

	static void capture_cb(ma_device *dev, void *, const void *input, ma_uint32 frames) {
		auto *self = static_cast<Impl *>(dev->pUserData);
		auto *src = static_cast<const int16_t *>(input);
		self->frames_in.fetch_add(frames, std::memory_order_relaxed);
		ma_uint32 left = frames;
		while (left > 0) {
			ma_uint32 n = left;
			void *dst;
			if (ma_pcm_rb_acquire_write(&self->ring, &n, &dst) != MA_SUCCESS || n == 0)
				break;
			std::memcpy(dst, src, n * self->capture_channels * sizeof(int16_t));
			ma_pcm_rb_commit_write(&self->ring, n);
			src += n * self->capture_channels;
			left -= n;
		}
		if (left)
			self->overruns.fetch_add(left, std::memory_order_relaxed);
	}

	static void playback_cb(ma_device *dev, void *output, const void *, ma_uint32 frames) {
		auto *self = static_cast<Impl *>(dev->pUserData);
		auto *dst = static_cast<int16_t *>(output);
		size_t want = size_t(frames) * self->playback_channels;
		size_t pos = self->tx_pos.load(std::memory_order_relaxed);
		size_t n = std::min(want, self->tx.size() - pos);
		std::memcpy(dst, self->tx.data() + pos, n * sizeof(int16_t));
		std::memset(dst + n, 0, (want - n) * sizeof(int16_t));
		pos += n;
		self->tx_pos.store(pos, std::memory_order_relaxed);
		if (pos >= self->tx.size())
			self->tx_done.store(true, std::memory_order_release);
	}

	std::vector<AudioDevice> devices(bool want_capture) {
		std::vector<AudioDevice> out;
		if (!context_ok)
			return out;
		ma_device_info *play, *cap;
		ma_uint32 nplay, ncap;
		if (ma_context_get_devices(&context, &play, &nplay, &cap, &ncap) != MA_SUCCESS)
			return out;
		ma_device_info *list = want_capture ? cap : play;
		ma_uint32 count = want_capture ? ncap : nplay;
		for (ma_uint32 i = 0; i < count; ++i)
			out.push_back({list[i].name, list[i].isDefault != 0});
		return out;
	}

	// Looks the device up by name; false when the name is empty or missing.
	bool find_id(bool want_capture, const std::string &name, ma_device_id &id) {
		if (name.empty())
			return false;
#ifdef __ANDROID__
		// miniaudio lists only "default" devices on Android; the app picks a
		// device from Android's AudioManager and names it by its id.
		const std::string prefix = "aaudio:";
		if (name.compare(0, prefix.size(), prefix) == 0 && context.backend == ma_backend_aaudio) {
			char *end = nullptr;
			long n = std::strtol(name.c_str() + prefix.size(), &end, 10);
			if (end && *end == 0 && n > 0) {
				std::memset(&id, 0, sizeof id);
				id.aaudio = ma_int32(n);
				return true;
			}
			return false;
		}
#endif
		ma_device_info *play, *cap;
		ma_uint32 nplay, ncap;
		if (ma_context_get_devices(&context, &play, &nplay, &cap, &ncap) != MA_SUCCESS)
			return false;
		ma_device_info *list = want_capture ? cap : play;
		ma_uint32 count = want_capture ? ncap : nplay;
		for (ma_uint32 i = 0; i < count; ++i) {
			if (name == list[i].name) {
				id = list[i].id;
				return true;
			}
		}
		return false;
	}
};

AudioEngine::AudioEngine() : impl(new Impl) {}

AudioEngine::~AudioEngine() {
	stop_playback();
	stop_capture();
	if (impl->context_ok)
		ma_context_uninit(&impl->context);
}

bool AudioEngine::init(std::string &error) {
	if (impl->context_ok)
		return true;
	ma_context_config ctx_cfg = ma_context_config_init();
#if defined(__APPLE__) && TARGET_OS_IPHONE
	// The iOS app sets up the audio session itself (AppDelegate.swift):
	// play and record in measurement mode, which turns off the voice
	// processing (echo cancelling, noise suppression, AGC) that would mangle
	// the OFDM symbols. Keep miniaudio from replacing that category.
	ctx_cfg.coreaudio.sessionCategory = ma_ios_session_category_none;
#endif
	ma_result r = ma_context_init(nullptr, 0, &ctx_cfg, &impl->context);
	if (r != MA_SUCCESS) {
		error = std::string("cannot initialize audio: ") + ma_result_description(r);
		return false;
	}
	impl->context_ok = true;
	return true;
}

std::string AudioEngine::backend() const {
	return impl->context_ok ? ma_get_backend_name(impl->context.backend) : "none";
}

std::vector<AudioDevice> AudioEngine::capture_devices() {
	return impl->devices(true);
}

std::vector<AudioDevice> AudioEngine::playback_devices() {
	return impl->devices(false);
}

bool AudioEngine::start_capture(const std::string &device, int rate, int channels, std::string &error, std::string &note) {
	stop_capture();
	note.clear();
	ma_device_id id;
	bool found = impl->find_id(true, device, id);
	if (!device.empty() && !found) {
		error = "input device \"" + device + "\" is not connected";
		return false;
	}

	// Two seconds of headroom: the decoder occasionally takes a while.
	ma_result r = ma_pcm_rb_init(ma_format_s16, channels, 2 * rate, nullptr, nullptr, &impl->ring);
	if (r != MA_SUCCESS) {
		error = std::string("cannot allocate capture buffer: ") + ma_result_description(r);
		return false;
	}
	impl->ring_ok = true;
	impl->capture_channels = channels;
	impl->overruns = 0;

	ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
	cfg.capture.pDeviceID = found ? &id : nullptr;
	cfg.capture.format = ma_format_s16;
	cfg.capture.channels = channels;
	cfg.sampleRate = rate;
	cfg.periodSizeInMilliseconds = 20;
	cfg.performanceProfile = ma_performance_profile_conservative;
	// miniaudio resamples if the device can't run at `rate`; use a steeper
	// anti-aliasing filter than the default since we often go down to 8 kHz.
	cfg.resampling.linear.lpfOrder = MA_MAX_FILTER_ORDER;
	cfg.dataCallback = Impl::capture_cb;
	cfg.pUserData = impl.get();
#ifdef __ANDROID__
	// Android's default (voice recognition) input may run noise suppression
	// and AGC tuned for speech, which mangle the OFDM symbols: the decoder
	// then sees a signal but the preamble fails. Ask for the raw microphone
	// and fall back to voice recognition where that isn't supported.
	cfg.aaudio.inputPreset = ma_aaudio_input_preset_unprocessed;
	cfg.opensl.recordingPreset = ma_opensl_recording_preset_voice_unprocessed;
	r = ma_device_init(&impl->context, &cfg, &impl->capture);
	if (r != MA_SUCCESS) {
		cfg.aaudio.inputPreset = ma_aaudio_input_preset_voice_recognition;
		cfg.opensl.recordingPreset = ma_opensl_recording_preset_voice_recognition;
		r = ma_device_init(&impl->context, &cfg, &impl->capture);
	}
#else
	r = ma_device_init(&impl->context, &cfg, &impl->capture);
#endif
	if (r != MA_SUCCESS) {
		error = std::string("cannot open audio input: ") + ma_result_description(r);
		stop_capture();
		return false;
	}
	impl->capture_ok = true;
	r = ma_device_start(&impl->capture);
	if (r != MA_SUCCESS) {
		error = std::string("cannot start audio input: ") + ma_result_description(r);
		stop_capture();
		return false;
	}
	return true;
}

void AudioEngine::stop_capture() {
	if (impl->capture_ok) {
		ma_device_uninit(&impl->capture);
		impl->capture_ok = false;
	}
	if (impl->ring_ok) {
		ma_pcm_rb_uninit(&impl->ring);
		impl->ring_ok = false;
	}
}

bool AudioEngine::capturing() const {
	return impl->capture_ok && ma_device_is_started(&impl->capture);
}

size_t AudioEngine::read_capture(int16_t *out, size_t max_frames) {
	if (!impl->ring_ok)
		return 0;
	size_t total = 0;
	while (total < max_frames) {
		ma_uint32 n = static_cast<ma_uint32>(std::min<size_t>(max_frames - total, UINT32_MAX));
		void *src;
		if (ma_pcm_rb_acquire_read(&impl->ring, &n, &src) != MA_SUCCESS || n == 0)
			break;
		std::memcpy(out + total * impl->capture_channels, src, n * impl->capture_channels * sizeof(int16_t));
		ma_pcm_rb_commit_read(&impl->ring, n);
		total += n;
	}
	return total;
}

void AudioEngine::drain_capture() {
	if (!impl->ring_ok)
		return;
	ma_uint32 avail = ma_pcm_rb_available_read(&impl->ring);
	ma_pcm_rb_seek_read(&impl->ring, avail);
}

uint64_t AudioEngine::captured_frames() const {
	return impl->frames_in.load(std::memory_order_relaxed);
}

bool AudioEngine::device_present(bool capture, const std::string &name) {
	ma_device_id id;
	return name.empty() || impl->find_id(capture, name, id);
}

uint64_t AudioEngine::capture_overruns() const {
	return impl->overruns.load(std::memory_order_relaxed);
}

bool AudioEngine::play(std::vector<int16_t> samples, const std::string &device, int rate, int channels, std::string &error, std::string &note) {
	stop_playback();
	note.clear();
	ma_device_id id;
	bool found = impl->find_id(false, device, id);
	if (!device.empty() && !found) {
		error = "output device \"" + device + "\" is not connected";
		return false;
	}

	impl->tx = std::move(samples);
	impl->playback_channels = channels;
	impl->tx_pos = 0;
	impl->tx_done = false;

	ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
	cfg.playback.pDeviceID = found ? &id : nullptr;
	cfg.playback.format = ma_format_s16;
	cfg.playback.channels = channels;
	cfg.sampleRate = rate;
	cfg.periodSizeInMilliseconds = 20;
	cfg.performanceProfile = ma_performance_profile_conservative;
	cfg.resampling.linear.lpfOrder = MA_MAX_FILTER_ORDER;
	// Don't let miniaudio upmix a mono signal onto a stereo device in a way
	// that changes level; plain duplication is what radio interfaces expect.
	cfg.playback.channelMixMode = ma_channel_mix_mode_simple;
	cfg.noClip = MA_TRUE;
	cfg.dataCallback = Impl::playback_cb;
	cfg.pUserData = impl.get();
	ma_result r = ma_device_init(&impl->context, &cfg, &impl->playback);
	if (r != MA_SUCCESS) {
		error = std::string("cannot open audio output: ") + ma_result_description(r);
		return false;
	}
	impl->playback_ok = true;
	r = ma_device_start(&impl->playback);
	if (r != MA_SUCCESS) {
		error = std::string("cannot start audio output: ") + ma_result_description(r);
		stop_playback();
		return false;
	}
	return true;
}

bool AudioEngine::playback_finished() const {
	return impl->tx_done.load(std::memory_order_acquire);
}

bool AudioEngine::playing() const {
	return impl->playback_ok;
}

void AudioEngine::stop_playback() {
	if (impl->playback_ok) {
		ma_device_uninit(&impl->playback);
		impl->playback_ok = false;
	}
	impl->tx.clear();
}

}
