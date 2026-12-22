/*
Checks for the serial GPS reader, fed through a pseudo-terminal as if a
USB GPS receiver were plugged in
*/

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include <fcntl.h>
#include <unistd.h>

#include "nmea.hh"
#include "serial_gps.hh"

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

const char *kFix = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";

// Waits up to 2 s for cond().
template <typename F>
bool wait_for(F cond) {
	for (int i = 0; i < 200; ++i) {
		if (cond())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return cond();
}

void write_all(int fd, const std::string &s) {
	size_t done = 0;
	while (done < s.size()) {
		ssize_t n = ::write(fd, s.data() + done, s.size() - done);
		if (n <= 0)
			return;
		done += size_t(n);
	}
}

}

int main() {
	std::string error;
	SerialGps gps;
	CHECK(!gps.open("", kGpsDefaultBaud, error) && !error.empty(), "empty port opened");
	CHECK(!gps.open("/dev/does-not-exist", kGpsDefaultBaud, error) && !gps.is_open(), "missing port opened");
	CHECK(!gps.open("/dev/null", 1234, error), "odd baud rate accepted");

	int master = posix_openpt(O_RDWR | O_NOCTTY);
	if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
		std::printf("no pseudo-terminal available, skipping the serial checks\n");
		return failures ? 1 : 0;
	}
	std::string port = ptsname(master);

	CHECK(gps.open(port, kGpsDefaultBaud, error), "cannot open %s: %s", port.c_str(), error.c_str());
	CHECK(gps.current_gga().empty() && !gps.status().empty(), "data before any arrived");

	// Talking without a fix: "no fix yet".
	std::string nofix = "GPGGA,123519,,,,,0,00,,,M,,M,,";
	write_all(master, "$" + nofix + "*" + nmea_checksum(nofix) + "\r\n");
	CHECK(wait_for([&] { return gps.status() == "the GPS has no position fix yet"; }), "status '%s'",
		gps.status().c_str());

	// A fix arrives in two pieces.
	std::string fix = kFix;
	write_all(master, fix.substr(0, 30));
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	write_all(master, fix.substr(30) + "\r\n");
	CHECK(wait_for([&] { return gps.current_gga() == kFix; }), "got '%s'", gps.current_gga().c_str());
	CHECK(gps.status().empty(), "status with a fix: '%s'", gps.status().c_str());

	gps.close();
	CHECK(!gps.is_open() && gps.current_gga().empty(), "data after close");
	::close(master);
	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
