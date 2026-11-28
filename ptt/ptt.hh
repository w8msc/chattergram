/*
Push-to-talk control for radio interfaces

Serial RTS or DTR (Digirig, AIOC in serial mode, most USB serial adapters)
and CM108-style USB sound cards that key the radio from a HID GPIO pin
(AIOC, many DIY interfaces). No Qt dependency.

Not thread-safe: call every method from the same thread.
*/

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace chattergram {

enum class PttMethod { None, SerialRts, SerialDtr, Cm108 };

// "none", "rts", "dtr" or "cm108"; used in settings and on the command line.
const char *ptt_method_name(PttMethod method);

bool parse_ptt_method(const std::string &name, PttMethod &method);

struct PttPort {
	std::string id;    // what Ptt::open() takes, e.g. /dev/cu.usbserial-1 or /dev/hidraw2
	std::string name;  // for display
};

// Serial ports for the RTS and DTR methods, CM108-compatible HID devices
// for Cm108, nothing for None.
std::vector<PttPort> ptt_ports(PttMethod method);

constexpr int kCm108DefaultGpio = 3;  // AIOC and most CM108 interfaces

// Ptt::open() rejects anything outside this range.
constexpr int kCm108MinGpio = 1;
constexpr int kCm108MaxGpio = 8;

// Adds lead_ms of silence before the samples, so the radio has keyed up
// before the signal starts, and tail_ms after, so sound card buffering and
// the radio's own delay don't clip its end.
void add_ptt_padding(std::vector<int16_t> &samples, int rate, int channels, int lead_ms, int tail_ms);

class Ptt {
public:
	Ptt();

	~Ptt();  // releases and closes

	Ptt(const Ptt &) = delete;

	Ptt &operator=(const Ptt &) = delete;

	// Closes any port opened before, then opens this one with PTT released.
	// For Cm108 an empty port picks the first compatible device. With None
	// nothing is opened and open() succeeds.
	bool open(PttMethod method, const std::string &port, int gpio, std::string &error);

	// Releases PTT, then closes the port.
	void close();

	bool is_open() const;

	// Keys (true) or releases (false) the transmitter.
	bool set(bool keyed, std::string &error);

	bool keyed() const;

	struct Impl;

private:
	std::unique_ptr<Impl> impl;
};

}
