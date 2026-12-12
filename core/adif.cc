/*
ADIF log writer (.adif files)
*/

#include "adif.hh"

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace chattergram {

namespace {

// ASCII replacements for U+00C0..U+00FF; '\0' entries handled separately.
const char latin1[] =
	"AAAAAA\0CEEEEIIII"  // C0-CF (C6 = AE)
	"DNOOOOOxOUUUUY\0\0" // D0-DF (DE = TH, DF = ss)
	"aaaaaa\0ceeeeiiii"  // E0-EF (E6 = ae)
	"dnooooo/ouuuuy\0y"; // F0-FF (FE = th)

// ASCII replacements for U+0100..U+017F (Latin Extended-A, which covers
// Polish, Czech, Hungarian, Turkish, ...). Ligatures handled separately.
const char latin_ext_a[] =
	"AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIi"
	"IiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTt"
	"UuUuUuUuUuUuWwYyYZzZzZzs";

void append_code_point(std::string &out, uint32_t cp) {
	if (cp == '\n' || cp == '\r' || cp == '\t') {
		if (!out.empty() && out.back() != ' ')
			out += ' ';
		return;
	}
	if (cp >= 32 && cp <= 126) {
		out += static_cast<char>(cp);
		return;
	}
	switch (cp) {
		case 0x00A0: out += ' '; return;
		case 0x00C6: out += "AE"; return;
		case 0x00DE: out += "TH"; return;
		case 0x00DF: out += "ss"; return;
		case 0x00E6: out += "ae"; return;
		case 0x00FE: out += "th"; return;
		case 0x0132: out += "IJ"; return;
		case 0x0133: out += "ij"; return;
		case 0x0152: out += "OE"; return;
		case 0x0153: out += "oe"; return;
		case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: out += '-'; return;
		case 0x2018: case 0x2019: case 0x201A: case 0x2032: out += '\''; return;
		case 0x201C: case 0x201D: case 0x201E: case 0x2033: out += '"'; return;
		case 0x2026: out += "..."; return;
		case 0x00B0: out += "deg"; return;
	}
	if (cp >= 0xC0 && cp <= 0xFF && latin1[cp - 0xC0]) {
		out += latin1[cp - 0xC0];
		return;
	}
	if (cp >= 0x100 && cp <= 0x17F) {
		out += latin_ext_a[cp - 0x100];
		return;
	}
	if (cp >= 0x300 && cp <= 0x36F)
		return; // combining accent: keep the base letter only
	out += '?';
}

void field(std::string &out, const char *name, std::string_view value) {
	if (value.empty())
		return;
	out += '<';
	out += name;
	out += ':';
	out += std::to_string(value.size());
	out += '>';
	out += value;
	out += ' ';
}

std::string format_time(std::time_t t, const char *fmt) {
	std::tm tm{};
	gmtime_r(&t, &tm);
	char buf[32];
	std::strftime(buf, sizeof(buf), fmt, &tm);
	return buf;
}

}

std::string adif_ascii(std::string_view s) {
	std::string out;
	size_t i = 0;
	while (i < s.size()) {
		unsigned char c = s[i];
		uint32_t cp;
		int len;
		if (c < 0x80) {
			cp = c;
			len = 1;
		} else if ((c & 0xE0) == 0xC0) {
			cp = c & 0x1F;
			len = 2;
		} else if ((c & 0xF0) == 0xE0) {
			cp = c & 0x0F;
			len = 3;
		} else if ((c & 0xF8) == 0xF0) {
			cp = c & 0x07;
			len = 4;
		} else {
			out += '?';
			++i;
			continue;
		}
		bool ok = i + len <= s.size();
		for (int k = 1; ok && k < len; ++k) {
			unsigned char cc = s[i + k];
			ok = (cc & 0xC0) == 0x80;
			cp = (cp << 6) | (cc & 0x3F);
		}
		if (!ok) {
			out += '?';
			++i;
			continue;
		}
		append_code_point(out, cp);
		i += len;
	}
	while (!out.empty() && out.back() == ' ')
		out.pop_back();
	return out;
}

namespace {

// Band enumeration, ADIF 3.1.8 section III.B.4 (amateur allocations).
struct Band {
	const char *name;
	double lo, hi;
};

const Band bands[] = {
	{"2190m", 0.1357, 0.1378}, {"630m", 0.472, 0.479}, {"560m", 0.501, 0.504},
	{"160m", 1.8, 2.0}, {"80m", 3.5, 4.0}, {"60m", 5.06, 5.45}, {"40m", 7.0, 7.3},
	{"30m", 10.1, 10.15}, {"20m", 14.0, 14.35}, {"17m", 18.068, 18.168},
	{"15m", 21.0, 21.45}, {"12m", 24.890, 24.99}, {"10m", 28.0, 29.7},
	{"8m", 40.0, 45.0}, {"6m", 50.0, 54.0}, {"5m", 54.000001, 69.9}, {"4m", 70.0, 71.0},
	{"2m", 144.0, 148.0}, {"1.25m", 222.0, 225.0}, {"70cm", 420.0, 450.0},
	{"33cm", 902.0, 928.0}, {"23cm", 1240.0, 1300.0}, {"13cm", 2300.0, 2450.0},
};

bool same_name(std::string_view a, std::string_view b) {
	if (a.size() != b.size())
		return false;
	for (size_t i = 0; i < a.size(); ++i)
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
			return false;
	return true;
}

}

std::string adif_band(double mhz) {
	for (const auto &b : bands)
		if (mhz >= b.lo && mhz <= b.hi)
			return b.name;
	return {};
}

const std::vector<std::string> &adif_vhf_uhf_bands() {
	static const std::vector<std::string> list = [] {
		std::vector<std::string> v;
		for (const auto &b : bands)
			if (b.lo >= 30 && b.hi <= 3000)
				v.push_back(b.name);
		return v;
	}();
	return list;
}

bool adif_band_known(std::string_view band) {
	for (const auto &b : bands)
		if (same_name(b.name, band))
			return true;
	return false;
}

bool is_cq_call(std::string_view text) {
	size_t i = 0;
	while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
		++i;
	if (text.size() - i < 2 || std::toupper(static_cast<unsigned char>(text[i])) != 'C' ||
			std::toupper(static_cast<unsigned char>(text[i + 1])) != 'Q')
		return false;
	if (i + 2 == text.size())
		return true;
	// The word must end at "CQ": a letter, digit, underscore or any non-ASCII
	// (UTF-8) character right after it makes another word ("CQD").
	unsigned char next = static_cast<unsigned char>(text[i + 2]);
	return next < 0x80 && !std::isalnum(next) && next != '_';
}

std::string grid_in_message(std::string_view text) {
	auto alnum = [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
	};
	auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; };
	auto word_at = [&](size_t i, std::string_view w) {
		if (i + w.size() > text.size())
			return false;
		for (size_t k = 0; k < w.size(); ++k)
			if (lower(text[i + k]) != w[k])
				return false;
		return true;
	};
	for (size_t i = 0; i < text.size(); ++i) {
		if (!word_at(i, "grid") || (i > 0 && alnum(text[i - 1])))
			continue;
		size_t p = i + 4;
		size_t q = p;
		while (q < text.size() && text[q] == ' ')
			++q;
		if (word_at(q, "square"))
			p = q + 6;
		if (p < text.size() && alnum(text[p]))
			continue; // "gridlock", "grids"
		while (p < text.size() && (text[p] == ' ' || text[p] == ':' || text[p] == '\t'))
			++p;
		size_t end = p;
		while (end < text.size() && alnum(text[end]))
			++end;
		std::string_view g = text.substr(p, end - p);
		if ((g.size() != 4 && g.size() != 6) || !valid_gridsquare(g))
			continue;
		std::string out(g);
		for (size_t k = 0; k < out.size(); ++k)
			out[k] = k < 2 ? char(out[k] >= 'a' ? out[k] - 'a' + 'A' : out[k]) : k >= 4 ? lower(out[k]) : out[k];
		return out;
	}
	return {};
}

bool valid_gridsquare(std::string_view g) {
	if (g.size() != 2 && g.size() != 4 && g.size() != 6 && g.size() != 8)
		return false;
	for (size_t i = 0; i < g.size(); ++i) {
		char c = g[i];
		switch (i) {
			case 0:
			case 1:
				if (!((c >= 'A' && c <= 'R') || (c >= 'a' && c <= 'r')))
					return false;
				break;
			case 4:
			case 5:
				if (!((c >= 'A' && c <= 'X') || (c >= 'a' && c <= 'x')))
					return false;
				break;
			default:
				if (c < '0' || c > '9')
					return false;
		}
	}
	return true;
}

std::string adif_header(std::string_view program_version, std::time_t now) {
	std::string h = "ChatterGram ADIF log, created " + format_time(now, "%Y-%m-%d %H:%M:%SZ") + "\n";
	field(h, "ADIF_VER", kAdifVersion);
	field(h, "CREATED_TIMESTAMP", format_time(now, "%Y%m%d %H%M%S"));
	field(h, "PROGRAMID", "ChatterGram");
	field(h, "PROGRAMVERSION", adif_ascii(program_version));
	h += "<EOH>\n";
	return h;
}

std::string adif_record(const AdifRecord &r) {
	std::string out;
	field(out, "CALL", adif_ascii(r.call));
	field(out, "QSO_DATE", format_time(r.time, "%Y%m%d"));
	field(out, "TIME_ON", format_time(r.time, "%H%M%S"));
	if (r.time_off > 0) {
		field(out, "QSO_DATE_OFF", format_time(r.time_off, "%Y%m%d"));
		field(out, "TIME_OFF", format_time(r.time_off, "%H%M%S"));
	}
	field(out, "MODE", "OFDM");
	std::string band = r.band;
	for (const auto &b : bands)
		if (same_name(b.name, band))
			band = b.name; // canonical spelling, e.g. "70CM" -> "70cm"
	bool freq_ok = r.freq_mhz > 0 && (band.empty() || adif_band(r.freq_mhz) == band);
	if (freq_ok) {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.6f", r.freq_mhz);
		// Trim trailing zeros: 14.070000 -> 14.07
		std::string f = buf;
		while (f.back() == '0')
			f.pop_back();
		if (f.back() == '.')
			f.pop_back();
		field(out, "FREQ", f);
		if (band.empty())
			band = adif_band(r.freq_mhz);
	}
	if (adif_band_known(band))
		field(out, "BAND", band);
	field(out, "STATION_CALLSIGN", adif_ascii(r.station_callsign));
	if (valid_gridsquare(r.gridsquare))
		field(out, "GRIDSQUARE", r.gridsquare);
	field(out, "RST_SENT", adif_ascii(r.rst_sent));
	field(out, "RST_RCVD", adif_ascii(r.rst_rcvd));
	if (valid_gridsquare(r.my_gridsquare))
		field(out, "MY_GRIDSQUARE", r.my_gridsquare);
	field(out, "COMMENT", adif_ascii(r.comment));
	out += "<EOR>\n";
	return out;
}

bool adif_append(const std::string &path, const AdifRecord &record, std::string_view program_version, std::string &error) {
	namespace fs = std::filesystem;
	std::error_code ec;
	fs::path p(path);
	if (p.has_parent_path())
		fs::create_directories(p.parent_path(), ec);
	bool fresh = !fs::exists(p, ec) || fs::file_size(p, ec) == 0;
	FILE *f = std::fopen(path.c_str(), "ab");
	if (!f) {
		error = "cannot open " + path + ": " + std::strerror(errno);
		return false;
	}
	std::string text;
	if (fresh)
		text = adif_header(program_version, std::time(nullptr));
	text += adif_record(record);
	bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	ok &= std::fclose(f) == 0;
	if (!ok)
		error = "error writing " + path;
	return ok;
}

}
