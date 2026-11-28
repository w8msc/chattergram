/*
Minimal 16 bit PCM WAV reader and writer
*/

#include "wav.hh"

#include <cstdio>
#include <cstring>
#include <cerrno>

namespace chattergram {

namespace {

uint32_t le32(const uint8_t *p) {
	return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24);
}

uint16_t le16(const uint8_t *p) {
	return p[0] | (p[1] << 8);
}

void put32(std::vector<uint8_t> &v, uint32_t x) {
	for (int i = 0; i < 4; ++i)
		v.push_back((x >> (8 * i)) & 255);
}

void put16(std::vector<uint8_t> &v, uint16_t x) {
	v.push_back(x & 255);
	v.push_back(x >> 8);
}

bool slurp(const std::string &path, std::vector<uint8_t> &data, std::string &error) {
	FILE *f = path == "-" ? stdin : std::fopen(path.c_str(), "rb");
	if (!f) {
		error = "cannot open " + path + ": " + std::strerror(errno);
		return false;
	}
	uint8_t buf[65536];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		data.insert(data.end(), buf, buf + n);
	bool ok = !std::ferror(f);
	if (f != stdin)
		std::fclose(f);
	if (!ok)
		error = "error reading " + path;
	return ok;
}

}

bool read_wav(const std::string &path, Wav &wav, std::string &error) {
	std::vector<uint8_t> data;
	if (!slurp(path, data, error))
		return false;
	if (data.size() < 12 || std::memcmp(data.data(), "RIFF", 4) || std::memcmp(data.data() + 8, "WAVE", 4)) {
		error = path + " is not a RIFF/WAVE file";
		return false;
	}
	bool have_fmt = false;
	size_t pos = 12;
	while (pos + 8 <= data.size()) {
		const uint8_t *chunk = data.data() + pos;
		uint32_t size = le32(chunk + 4);
		const uint8_t *body = chunk + 8;
		size_t avail = data.size() - pos - 8;
		if (!std::memcmp(chunk, "fmt ", 4)) {
			if (size < 16 || avail < 16) {
				error = "truncated fmt chunk";
				return false;
			}
			uint16_t format = le16(body);
			wav.channels = le16(body + 2);
			wav.rate = static_cast<int>(le32(body + 4));
			uint16_t bits = le16(body + 14);
			// WAVE_FORMAT_EXTENSIBLE: the real format is the first two bytes of the subformat GUID.
			if (format == 0xFFFE && size >= 26 && avail >= 26)
				format = le16(body + 24);
			if (format != 1 || bits != 16) {
				error = "only 16 bit integer PCM is supported";
				return false;
			}
			if (wav.channels < 1 || wav.channels > 2) {
				error = "only mono or stereo is supported";
				return false;
			}
			have_fmt = true;
		} else if (!std::memcmp(chunk, "data", 4)) {
			if (!have_fmt) {
				error = "data chunk before fmt chunk";
				return false;
			}
			// Tolerate streaming writers that leave the size as 0 or 0xFFFFFFFF.
			size_t len = (size == 0 || size > avail) ? avail : size;
			len -= len % (2 * wav.channels);
			wav.samples.resize(len / 2);
			for (size_t i = 0; i < wav.samples.size(); ++i)
				wav.samples[i] = static_cast<int16_t>(le16(body + 2 * i));
			return true;
		}
		pos += 8 + size + (size & 1);
	}
	error = "no data chunk found";
	return false;
}

bool write_wav(const std::string &path, const Wav &wav, std::string &error) {
	std::vector<uint8_t> out;
	uint32_t bytes = static_cast<uint32_t>(wav.samples.size() * 2);
	out.insert(out.end(), {'R', 'I', 'F', 'F'});
	put32(out, 36 + bytes);
	out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
	put32(out, 16);
	put16(out, 1);
	put16(out, wav.channels);
	put32(out, wav.rate);
	put32(out, wav.rate * wav.channels * 2);
	put16(out, wav.channels * 2);
	put16(out, 16);
	out.insert(out.end(), {'d', 'a', 't', 'a'});
	put32(out, bytes);
	for (int16_t s : wav.samples)
		put16(out, static_cast<uint16_t>(s));

	FILE *f = path == "-" ? stdout : std::fopen(path.c_str(), "wb");
	if (!f) {
		error = "cannot create " + path + ": " + std::strerror(errno);
		return false;
	}
	bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
	ok &= (f == stdout ? std::fflush(f) : std::fclose(f)) == 0;
	if (!ok)
		error = "error writing " + path;
	return ok;
}

}
