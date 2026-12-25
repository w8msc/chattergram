/*
GPS position as an NMEA 0183 GGA sentence, for the <GPS> macro

A serial or USB GPS receiver sends its own GGA sentences, which are passed
on as received (NmeaReader picks the latest one with a fix). A position
from the operating system (Android, macOS Location Services, GeoClue) is
turned into one with format_gga(). No Qt dependency.
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace chattergram {

// A fix older than this is not current: <GPS> then has nothing to insert.
constexpr int kGpsMaxAgeSeconds = 30;

struct GpsFix {
	double latitude = 0;   // degrees, north positive
	double longitude = 0;  // degrees, east positive
	bool has_altitude = false;
	double altitude_m = 0; // above mean sea level
	int satellites = -1;   // -1 if unknown
	double hdop = -1;      // horizontal dilution of precision, -1 if unknown
	int64_t utc_ms = 0;    // time of the fix, milliseconds since 1970 (UTC)
};

// The two hex digits of an NMEA checksum: the XOR of the characters
// between "$" and "*" (body excludes both).
std::string nmea_checksum(std::string_view body);

// A $GPGGA sentence for the fix (fix quality 1, GPS), without line ending,
// e.g. $GPGGA,143005.00,4124.8963,N,08151.6838,W,1,08,0.9,250.0,M,,M,,*4F.
// Unknown satellites, HDOP or altitude leave their fields empty.
std::string format_gga(const GpsFix &fix);

// True if line is a GGA sentence from any talker ($GPGGA, $GNGGA, ...)
// with a valid checksum, a position and a fix (quality 1 to 8); fills fix
// with what it carries (not utc_ms: GGA has no date). Line endings and
// surrounding spaces are ignored.
bool parse_gga(std::string_view line, GpsFix *fix = nullptr);

// Splits the byte stream from a GPS receiver into sentences and keeps the
// latest GGA with a fix, exactly as received. Not thread-safe.
class NmeaReader {
public:
	// now_ms: when these bytes arrived (milliseconds, any monotonic clock).
	void feed(const char *data, size_t size, int64_t now_ms);

	// The latest GGA with a fix if it arrived within kGpsMaxAgeSeconds of
	// now_ms, otherwise empty.
	std::string current_gga(int64_t now_ms) const;

	// True once any valid NMEA sentence arrived (the receiver talks, even
	// without a fix yet).
	bool heard() const {
		return heard_any;
	}

private:
	void line_done(int64_t now_ms);

	std::string line;
	std::string gga;
	int64_t gga_ms = 0;
	bool heard_any = false;
};

}
