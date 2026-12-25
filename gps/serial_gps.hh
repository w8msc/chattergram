/*
GPS receiver on a serial or USB port, for the <GPS> macro

Reads the receiver's NMEA 0183 sentences on its own thread and keeps the
latest GGA with a fix (core/nmea). macOS and Linux; no Qt dependency. The
ports are the serial ports PTT lists (ptt_ports()).
*/

#pragma once

#include <memory>
#include <string>
#include <vector>

namespace chattergram {

// Most USB receivers (u-blox and others) talk at 9600; older ones at 4800.
constexpr int kGpsDefaultBaud = 9600;

const std::vector<int> &gps_baud_rates();

class SerialGps {
public:
	SerialGps();

	~SerialGps();  // closes

	SerialGps(const SerialGps &) = delete;

	SerialGps &operator=(const SerialGps &) = delete;

	// Closes any port opened before, then opens this one and starts reading.
	bool open(const std::string &port, int baud, std::string &error);

	void close();

	bool is_open() const;

	// The latest GGA with a fix if it is current (kGpsMaxAgeSeconds),
	// otherwise empty. Thread-safe.
	std::string current_gga() const;

	// What a user should know when current_gga() is empty: no data, no
	// fix yet, or a read error (receiver unplugged). Empty while there is a
	// current fix. Thread-safe.
	std::string status() const;

	struct Impl;

private:
	std::unique_ptr<Impl> impl;
};

}
