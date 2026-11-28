/*
Minimal 16 bit PCM WAV reader and writer
*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace chattergram {

struct Wav {
	int rate = 0;
	int channels = 0;
	std::vector<int16_t> samples; // interleaved

	size_t frames() const {
		return channels ? samples.size() / channels : 0;
	}
};

// Path "-" means stdin / stdout. On failure returns false and sets error.
bool read_wav(const std::string &path, Wav &wav, std::string &error);

bool write_wav(const std::string &path, const Wav &wav, std::string &error);

}
