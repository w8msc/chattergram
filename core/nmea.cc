/*
GPS position as an NMEA 0183 GGA sentence
*/

#include "nmea.hh"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace chattergram {

namespace {

// ddmm.mmmm (latitude, 2 degree digits) or dddmm.mmmm (longitude, 3), in
// whole ten-thousandths of a minute so rounding carries into the degrees.
std::string degrees_minutes(double degrees, int degree_digits) {
	long long t = std::llround(std::fabs(degrees) * 60 * 10000);
	long long d = t / 600000, m = t % 600000;
	char buf[32];
	std::snprintf(buf, sizeof buf, "%0*lld%02lld.%04lld", degree_digits, d, m / 10000, m % 10000);
	return buf;
}

std::vector<std::string_view> split(std::string_view s, char sep) {
	std::vector<std::string_view> out;
	size_t p = 0;
	while (true) {
		size_t q = s.find(sep, p);
		if (q == std::string_view::npos) {
			out.push_back(s.substr(p));
			return out;
		}
		out.push_back(s.substr(p, q - p));
		p = q + 1;
	}
}

bool to_double(std::string_view s, double &v) {
	if (s.empty() || s.size() > 31)
		return false;
	char buf[32];
	s.copy(buf, s.size());
	buf[s.size()] = 0;
	char *end = nullptr;
	v = std::strtod(buf, &end);
	return end == buf + s.size();
}

// ddmm.mmmm -> degrees.
bool from_degrees_minutes(std::string_view s, char hemisphere, char negative, double &v) {
	double raw;
	if (!to_double(s, raw) || raw < 0)
		return false;
	double d = std::floor(raw / 100);
	double m = raw - d * 100;
	if (m >= 60)
		return false;
	v = d + m / 60;
	if (hemisphere == negative)
		v = -v;
	return true;
}

std::string_view trim(std::string_view s) {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
		s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
		s.remove_suffix(1);
	return s;
}

}

std::string nmea_checksum(std::string_view body) {
	unsigned char x = 0;
	for (char c : body)
		x ^= static_cast<unsigned char>(c);
	char buf[3];
	std::snprintf(buf, sizeof buf, "%02X", x);
	return buf;
}

namespace {

// "$...*hh" with a matching checksum (either case); returns the body.
bool valid_sentence(std::string_view line, std::string_view &body) {
	if (line.size() < 7 || line.front() != '$')
		return false;
	size_t star = line.rfind('*');
	if (star == std::string_view::npos || star + 3 != line.size())
		return false;
	body = line.substr(1, star - 1);
	std::string want = nmea_checksum(body);
	for (int i = 0; i < 2; ++i)
		if (std::toupper(static_cast<unsigned char>(line[star + 1 + i])) != want[i])
			return false;
	return true;
}

}

std::string format_gga(const GpsFix &fix) {
	long long ms_of_day = ((fix.utc_ms % 86400000) + 86400000) % 86400000;
	long long cs = ms_of_day / 10; // hundredths of a second
	char time[16];
	std::snprintf(time, sizeof time, "%02lld%02lld%02lld.%02lld", cs / 360000, cs / 6000 % 60, cs / 100 % 60, cs % 100);
	std::string body = "GPGGA,";
	body += time;
	body += ',' + degrees_minutes(fix.latitude, 2) + (fix.latitude < 0 ? ",S," : ",N,");
	body += degrees_minutes(fix.longitude, 3) + (fix.longitude < 0 ? ",W," : ",E,");
	body += "1,";
	char buf[32];
	if (fix.satellites >= 0) {
		std::snprintf(buf, sizeof buf, "%02d", fix.satellites > 99 ? 99 : fix.satellites);
		body += buf;
	}
	body += ',';
	if (fix.hdop >= 0) {
		std::snprintf(buf, sizeof buf, "%.1f", fix.hdop);
		body += buf;
	}
	body += ',';
	if (fix.has_altitude) {
		std::snprintf(buf, sizeof buf, "%.1f", fix.altitude_m);
		body += buf;
	}
	// Altitude unit, geoid separation (unknown) and its unit, DGPS age and
	// station (none).
	body += ",M,,M,,";
	return "$" + body + "*" + nmea_checksum(body);
}

bool parse_gga(std::string_view line, GpsFix *fix) {
	std::string_view body;
	if (!valid_sentence(trim(line), body))
		return false;
	auto f = split(body, ',');
	if (f.size() < 10 || f[0].size() != 5 || f[0].substr(2) != "GGA")
		return false;
	int quality = f[6].size() == 1 ? f[6][0] - '0' : 0;
	if (quality < 1 || quality > 8)
		return false;
	if (f[3].size() != 1 || (f[3][0] != 'N' && f[3][0] != 'S') || f[5].size() != 1 || (f[5][0] != 'E' && f[5][0] != 'W'))
		return false;
	GpsFix g;
	if (!from_degrees_minutes(f[2], f[3][0], 'S', g.latitude) || !from_degrees_minutes(f[4], f[5][0], 'W', g.longitude))
		return false;
	if (std::fabs(g.latitude) > 90 || std::fabs(g.longitude) > 180)
		return false;
	double v;
	if (to_double(f[7], v))
		g.satellites = static_cast<int>(v);
	if (to_double(f[8], v))
		g.hdop = v;
	if (to_double(f[9], v)) {
		g.has_altitude = true;
		g.altitude_m = v;
	}
	if (fix)
		*fix = g;
	return true;
}

void NmeaReader::feed(const char *data, size_t size, int64_t now_ms) {
	for (size_t i = 0; i < size; ++i) {
		char c = data[i];
		if (c == '\n' || c == '\r') {
			line_done(now_ms);
		} else if (c == '$') {
			// A new sentence starts: anything before it was cut off.
			line.assign(1, c);
		} else if (!line.empty() && line.size() < 100) {
			line += c;
		} else {
			line.clear(); // noise, or a sentence far longer than NMEA allows
		}
	}
}

void NmeaReader::line_done(int64_t now_ms) {
	std::string_view s = trim(line);
	// Any sentence with a good checksum shows the receiver is talking.
	std::string_view body;
	if (valid_sentence(s, body))
		heard_any = true;
	if (parse_gga(s)) {
		gga = std::string(s);
		gga_ms = now_ms;
	}
	line.clear();
}

std::string NmeaReader::current_gga(int64_t now_ms) const {
	if (gga.empty() || now_ms - gga_ms > int64_t(kGpsMaxAgeSeconds) * 1000)
		return {};
	return gga;
}

}
