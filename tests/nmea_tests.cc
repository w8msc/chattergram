/*
Checks for the NMEA 0183 GGA sentences behind the <GPS> macro
*/

#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "nmea.hh"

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

// The textbook example sentence, checksum 47.
const char *kExample = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";

void test_checksum_and_parse() {
	std::string body = std::string(kExample).substr(1, std::string(kExample).find('*') - 1);
	CHECK(nmea_checksum(body) == "47", "checksum %s", nmea_checksum(body).c_str());

	GpsFix f;
	CHECK(parse_gga(kExample, &f), "example rejected");
	CHECK(std::fabs(f.latitude - (48 + 7.038 / 60)) < 1e-9, "latitude %.9f", f.latitude);
	CHECK(std::fabs(f.longitude - (11 + 31.0 / 60)) < 1e-9, "longitude %.9f", f.longitude);
	CHECK(f.satellites == 8 && std::fabs(f.hdop - 0.9) < 1e-9, "sats %d hdop %.2f", f.satellites, f.hdop);
	CHECK(f.has_altitude && std::fabs(f.altitude_m - 545.4) < 1e-9, "altitude %.2f", f.altitude_m);

	CHECK(parse_gga(std::string(kExample) + "\r\n"), "line ending rejected");
	CHECK(parse_gga("$GNGGA,123519,4807.038,S,01131.000,W,2,08,0.9,545.4,M,46.9,M,,*" +
		nmea_checksum("GNGGA,123519,4807.038,S,01131.000,W,2,08,0.9,545.4,M,46.9,M,,"), &f) &&
		f.latitude < 0 && f.longitude < 0, "GN talker or south/west rejected");
	// A checksum in lower case hex is accepted too.
	std::string body2 = "GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,X";
	std::string sum = nmea_checksum(body2);
	for (char &c : sum)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	CHECK(sum.find_first_of("abcdef") == std::string::npos || parse_gga("$" + body2 + "*" + sum),
		"lower case checksum %s rejected", sum.c_str());

	// Wrong checksum, no checksum, no fix, no position, other sentences.
	CHECK(!parse_gga("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*48"), "bad checksum");
	CHECK(!parse_gga("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,"), "no checksum");
	std::string nofix = "GPGGA,123519,,,,,0,00,,,M,,M,,";
	CHECK(!parse_gga("$" + nofix + "*" + nmea_checksum(nofix)), "no fix accepted");
	std::string q0 = "GPGGA,123519,4807.038,N,01131.000,E,0,08,0.9,545.4,M,46.9,M,,";
	CHECK(!parse_gga("$" + q0 + "*" + nmea_checksum(q0)), "quality 0 accepted");
	std::string rmc = "GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W";
	CHECK(!parse_gga("$" + rmc + "*" + nmea_checksum(rmc)), "RMC accepted as GGA");
	CHECK(!parse_gga(""), "empty accepted");
}

void test_format() {
	GpsFix f;
	f.latitude = 41 + 24.8963 / 60;
	f.longitude = -(81 + 51.6838 / 60);
	f.has_altitude = true;
	f.altitude_m = 250;
	f.satellites = 8;
	f.hdop = 0.9;
	f.utc_ms = ((14LL * 60 + 30) * 60 + 5) * 1000 + 250 + 86400000LL * 20000; // 14:30:05.25 some day
	std::string s = format_gga(f);
	std::string want_body = "GPGGA,143005.25,4124.8963,N,08151.6838,W,1,08,0.9,250.0,M,,M,,";
	CHECK(s == "$" + want_body + "*" + nmea_checksum(want_body), "got %s", s.c_str());
	CHECK(s.size() < 90, "too long for a message: %zu", s.size());
	GpsFix back;
	CHECK(parse_gga(s, &back), "own sentence rejected: %s", s.c_str());
	CHECK(std::fabs(back.latitude - f.latitude) < 1e-6 && std::fabs(back.longitude - f.longitude) < 1e-6,
		"round trip %.7f %.7f", back.latitude, back.longitude);

	// Unknown satellites, HDOP and altitude leave their fields empty.
	GpsFix bare;
	bare.latitude = -33.5;
	bare.longitude = 151.25;
	s = format_gga(bare);
	CHECK(s.rfind("$GPGGA,000000.00,3330.0000,S,15115.0000,E,1,,,,M,,M,,*", 0) == 0, "bare: %s", s.c_str());
	CHECK(parse_gga(s), "bare sentence rejected: %s", s.c_str());

	// Rounding carries into the degrees instead of printing 60 minutes.
	GpsFix carry;
	carry.latitude = 40.99999999;
	carry.longitude = 0;
	s = format_gga(carry);
	CHECK(s.find(",4100.0000,N,00000.0000,E,") != std::string::npos, "carry: %s", s.c_str());
}

void test_reader() {
	NmeaReader r;
	CHECK(!r.heard() && r.current_gga(0).empty(), "fresh reader has data");
	std::string rmc = "GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W";
	std::string stream = "garbage\r\n$" + rmc + "*" + nmea_checksum(rmc) + "\r\n";
	r.feed(stream.data(), stream.size(), 1000);
	CHECK(r.heard() && r.current_gga(1000).empty(), "RMC: heard %d", r.heard());

	// A sentence split over two reads, and one cut off by the next "$".
	std::string a = std::string(kExample).substr(0, 20), b = std::string(kExample).substr(20) + "\r\n";
	std::string cut = "$GPGGA,1235";
	r.feed(cut.data(), cut.size(), 2000);
	r.feed(a.data(), a.size(), 2000);
	r.feed(b.data(), b.size(), 2000);
	CHECK(r.current_gga(2000) == kExample, "got '%s'", r.current_gga(2000).c_str());

	// A fix without position afterwards keeps the last good one, until it
	// is too old.
	std::string nofix = "GPGGA,123520,,,,,0,00,,,M,,M,,";
	std::string line = "$" + nofix + "*" + nmea_checksum(nofix) + "\n";
	r.feed(line.data(), line.size(), 3000);
	CHECK(r.current_gga(3000) == kExample, "lost the fix");
	CHECK(r.current_gga(2000 + kGpsMaxAgeSeconds * 1000) == kExample, "stale too early");
	CHECK(r.current_gga(2001 + kGpsMaxAgeSeconds * 1000).empty(), "stale fix still current");
}

}

int main() {
	test_checksum_and_parse();
	test_format();
	test_reader();
	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
