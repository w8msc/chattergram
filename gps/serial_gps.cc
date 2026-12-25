/*
GPS receiver on a serial or USB port
*/

#include "serial_gps.hh"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include "nmea.hh"

namespace chattergram {

namespace {

int64_t now_ms() {
	using namespace std::chrono;
	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool baud_constant(int baud, speed_t &speed) {
	switch (baud) {
	case 4800: speed = B4800; return true;
	case 9600: speed = B9600; return true;
	case 19200: speed = B19200; return true;
	case 38400: speed = B38400; return true;
	case 57600: speed = B57600; return true;
	case 115200: speed = B115200; return true;
	default: return false;
	}
}

}

const std::vector<int> &gps_baud_rates() {
	static const std::vector<int> rates = {4800, 9600, 19200, 38400, 57600, 115200};
	return rates;
}

struct SerialGps::Impl {
	int fd = -1;
	std::thread reader;
	std::atomic<bool> stop{false};
	mutable std::mutex mutex;
	NmeaReader nmea;       // guarded by mutex
	std::string error;     // guarded by mutex: why reading stopped
	std::string port;

	void run() {
		char buf[512];
		while (!stop) {
			pollfd p{fd, POLLIN, 0};
			int r = ::poll(&p, 1, 200);
			if (r < 0 && errno == EINTR)
				continue;
			if (r < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
				std::lock_guard<std::mutex> lock(mutex);
				error = "GPS " + port + " stopped responding (unplugged?)";
				return;
			}
			if (r == 0)
				continue;
			ssize_t n = ::read(fd, buf, sizeof buf);
			if (n < 0 && (errno == EAGAIN || errno == EINTR))
				continue;
			if (n <= 0) {
				std::lock_guard<std::mutex> lock(mutex);
				error = "GPS " + port + " stopped responding (unplugged?)";
				return;
			}
			std::lock_guard<std::mutex> lock(mutex);
			nmea.feed(buf, size_t(n), now_ms());
		}
	}

	void close() {
		if (reader.joinable()) {
			stop = true;
			reader.join();
		}
		if (fd >= 0)
			::close(fd);
		fd = -1;
		stop = false;
		std::lock_guard<std::mutex> lock(mutex);
		nmea = NmeaReader();
		error.clear();
	}
};

SerialGps::SerialGps() : impl(new Impl) {}

SerialGps::~SerialGps() {
	impl->close();
}

bool SerialGps::open(const std::string &port, int baud, std::string &error) {
	impl->close();
	speed_t speed;
	if (port.empty()) {
		error = "no serial port chosen for the GPS";
		return false;
	}
	if (!baud_constant(baud, speed)) {
		error = "unsupported GPS baud rate " + std::to_string(baud);
		return false;
	}
	int fd = ::open(port.c_str(), O_RDONLY | O_NOCTTY | O_NONBLOCK);
	if (fd < 0) {
		error = "cannot open GPS " + port + ": " + std::strerror(errno);
#ifndef __APPLE__
		if (errno == EACCES)
			error += " (add yourself to the dialout group)";
#endif
		return false;
	}
	termios t{};
	if (tcgetattr(fd, &t) == 0) {
		cfmakeraw(&t);
		cfsetispeed(&t, speed);
		cfsetospeed(&t, speed);
		t.c_cflag |= CLOCAL | CREAD;
		tcsetattr(fd, TCSANOW, &t);
	}
	// Not every port is a real UART (a pseudo-terminal in tests, some USB
	// adapters): failing to set the speed is not fatal.
	impl->fd = fd;
	impl->port = port;
	impl->reader = std::thread([this] { impl->run(); });
	return true;
}

void SerialGps::close() {
	impl->close();
}

bool SerialGps::is_open() const {
	return impl->fd >= 0;
}

std::string SerialGps::current_gga() const {
	std::lock_guard<std::mutex> lock(impl->mutex);
	return impl->nmea.current_gga(now_ms());
}

std::string SerialGps::status() const {
	std::lock_guard<std::mutex> lock(impl->mutex);
	if (impl->fd < 0)
		return "GPS not open";
	if (!impl->error.empty())
		return impl->error;
	if (!impl->nmea.current_gga(now_ms()).empty())
		return {};
	if (!impl->nmea.heard())
		return "no data from the GPS on " + impl->port + " (check the port and baud rate)";
	return "the GPS has no position fix yet";
}

}
