/*
Push-to-talk control for radio interfaces
*/

#include "ptt.hh"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/hid/IOHIDManager.h>
#endif

namespace chattergram {

namespace {

// USB sound chips with CM108-style GPIO output reports, as Dire Wolf
// accepts them: C-Media CM108/CM119 family, SSS1621/1623, and the AIOC.
bool cm108_compatible(unsigned vid, unsigned pid) {
	if (vid == 0x0d8c)
		return true;
	if (vid == 0x0c76)
		return pid == 0x1605 || pid == 0x1607 || pid == 0x160b;
	return vid == 0x1209 && pid == 0x7388;
}

std::string errno_text(const std::string &what) {
	return what + ": " + std::strerror(errno);
}

std::vector<std::string> list_dir(const std::string &dir) {
	std::vector<std::string> names;
	if (DIR *d = opendir(dir.c_str())) {
		while (dirent *e = readdir(d)) {
			if (e->d_name[0] != '.')
				names.push_back(e->d_name);
		}
		closedir(d);
	}
	std::sort(names.begin(), names.end());
	return names;
}

bool starts_with(const std::string &s, const char *prefix) {
	return s.compare(0, std::strlen(prefix), prefix) == 0;
}

std::vector<PttPort> serial_ports() {
	std::vector<PttPort> ports;
#ifdef __APPLE__
	// The cu.* ("call-up") nodes open without waiting for carrier detect.
	for (const auto &n : list_dir("/dev")) {
		if (!starts_with(n, "cu.") || n == "cu.Bluetooth-Incoming-Port" || n == "cu.debug-console")
			continue;
		ports.push_back({"/dev/" + n, "/dev/" + n});
	}
#else
	// Stable names first: they survive replugging and reboots.
	for (const auto &n : list_dir("/dev/serial/by-id"))
		ports.push_back({"/dev/serial/by-id/" + n, n});
	for (const auto &n : list_dir("/dev")) {
		if (starts_with(n, "ttyUSB") || starts_with(n, "ttyACM"))
			ports.push_back({"/dev/" + n, "/dev/" + n});
	}
#endif
	return ports;
}

#ifdef __APPLE__

int hid_int(IOHIDDeviceRef dev, CFStringRef key) {
	int value = 0;
	auto ref = static_cast<CFTypeRef>(IOHIDDeviceGetProperty(dev, key));
	if (ref && CFGetTypeID(ref) == CFNumberGetTypeID())
		CFNumberGetValue(static_cast<CFNumberRef>(ref), kCFNumberIntType, &value);
	return value;
}

std::string hid_string(IOHIDDeviceRef dev, CFStringRef key) {
	auto ref = static_cast<CFTypeRef>(IOHIDDeviceGetProperty(dev, key));
	char buf[256] = {};
	if (ref && CFGetTypeID(ref) == CFStringGetTypeID())
		CFStringGetCString(static_cast<CFStringRef>(ref), buf, sizeof buf, kCFStringEncodingUTF8);
	return buf;
}

std::string hid_id(IOHIDDeviceRef dev) {
	char buf[64];
	std::snprintf(buf, sizeof buf, "%04x:%04x@%08x", hid_int(dev, CFSTR(kIOHIDVendorIDKey)) & 0xffff,
		hid_int(dev, CFSTR(kIOHIDProductIDKey)) & 0xffff, static_cast<unsigned>(hid_int(dev, CFSTR(kIOHIDLocationIDKey))));
	return buf;
}

CFDictionaryRef vendor_match(int vid) {
	CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &vid);
	const void *keys[] = {CFSTR(kIOHIDVendorIDKey)};
	const void *values[] = {num};
	CFDictionaryRef dict = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFRelease(num);
	return dict;
}

// Calls f(device) for every CM108-compatible HID device. The device is only
// valid during the call; retain it to keep it.
template <typename F>
void for_each_cm108(F f) {
	IOHIDManagerRef mgr = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
	if (!mgr)
		return;
	// Only match these vendors, so keyboards and mice are never touched.
	CFDictionaryRef dicts[] = {vendor_match(0x0d8c), vendor_match(0x0c76), vendor_match(0x1209)};
	CFArrayRef matching = CFArrayCreate(kCFAllocatorDefault, reinterpret_cast<const void **>(dicts), 3, &kCFTypeArrayCallBacks);
	for (CFDictionaryRef d : dicts)
		CFRelease(d);
	IOHIDManagerSetDeviceMatchingMultiple(mgr, matching);
	CFRelease(matching);
	if (CFSetRef set = IOHIDManagerCopyDevices(mgr)) {
		CFIndex n = CFSetGetCount(set);
		std::vector<const void *> devs(n);
		CFSetGetValues(set, devs.data());
		std::vector<IOHIDDeviceRef> found;
		for (const void *v : devs) {
			auto dev = static_cast<IOHIDDeviceRef>(const_cast<void *>(v));
			if (cm108_compatible(hid_int(dev, CFSTR(kIOHIDVendorIDKey)), hid_int(dev, CFSTR(kIOHIDProductIDKey))))
				found.push_back(dev);
		}
		// CFSet order is arbitrary; keep "first device" stable.
		std::sort(found.begin(), found.end(), [](IOHIDDeviceRef a, IOHIDDeviceRef b) { return hid_id(a) < hid_id(b); });
		for (IOHIDDeviceRef dev : found)
			f(dev);
		CFRelease(set);
	}
	CFRelease(mgr);
}

std::vector<PttPort> cm108_ports() {
	std::vector<PttPort> ports;
	for_each_cm108([&ports](IOHIDDeviceRef dev) {
		std::string product = hid_string(dev, CFSTR(kIOHIDProductKey));
		std::string id = hid_id(dev);
		ports.push_back({id, (product.empty() ? std::string("USB audio") : product) + " (" + id + ")"});
	});
	return ports;
}

#else

std::string read_file(const std::string &path) {
	std::ifstream f(path);
	return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

std::vector<PttPort> cm108_ports() {
	std::vector<PttPort> ports;
	for (const auto &n : list_dir("/sys/class/hidraw")) {
		std::string uevent = read_file("/sys/class/hidraw/" + n + "/device/uevent");
		unsigned bus = 0, vid = 0, pid = 0;
		std::string name;
		size_t pos = 0;
		while (pos < uevent.size()) {
			size_t end = uevent.find('\n', pos);
			if (end == std::string::npos)
				end = uevent.size();
			std::string line = uevent.substr(pos, end - pos);
			if (starts_with(line, "HID_ID="))
				std::sscanf(line.c_str() + 7, "%x:%x:%x", &bus, &vid, &pid);
			else if (starts_with(line, "HID_NAME="))
				name = line.substr(9);
			pos = end + 1;
		}
		if (!cm108_compatible(vid, pid))
			continue;
		std::string dev = "/dev/" + n;
		ports.push_back({dev, (name.empty() ? std::string("USB audio") : name) + " (" + dev + ")"});
	}
	return ports;
}

#endif

}

const char *ptt_method_name(PttMethod method) {
	switch (method) {
		case PttMethod::SerialRts: return "rts";
		case PttMethod::SerialDtr: return "dtr";
		case PttMethod::Cm108: return "cm108";
		case PttMethod::None: break;
	}
	return "none";
}

bool parse_ptt_method(const std::string &name, PttMethod &method) {
	for (PttMethod m : {PttMethod::None, PttMethod::SerialRts, PttMethod::SerialDtr, PttMethod::Cm108}) {
		if (name == ptt_method_name(m)) {
			method = m;
			return true;
		}
	}
	return false;
}

std::vector<PttPort> ptt_ports(PttMethod method) {
	switch (method) {
		case PttMethod::SerialRts:
		case PttMethod::SerialDtr:
			return serial_ports();
		case PttMethod::Cm108:
			return cm108_ports();
		case PttMethod::None:
			break;
	}
	return {};
}

void add_ptt_padding(std::vector<int16_t> &samples, int rate, int channels, int lead_ms, int tail_ms) {
	size_t lead = size_t(std::max(lead_ms, 0)) * rate / 1000 * channels;
	size_t tail = size_t(std::max(tail_ms, 0)) * rate / 1000 * channels;
	samples.insert(samples.begin(), lead, 0);
	samples.insert(samples.end(), tail, 0);
}

struct Ptt::Impl {
	PttMethod method = PttMethod::None;
	int fd = -1;
	int mask = 0;  // CM108 GPIO bit
	bool keyed = false;
#ifdef __APPLE__
	IOHIDDeviceRef hid = nullptr;
#endif

	bool open_serial(const std::string &port, std::string &error) {
		if (port.empty()) {
			error = "no serial port chosen for PTT";
			return false;
		}
		fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
		if (fd < 0) {
			error = errno_text("cannot open " + port);
#ifndef __APPLE__
			if (errno == EACCES)
				error += " (add yourself to the dialout group)";
#endif
			return false;
		}
		// Opening a serial port raises both RTS and DTR; drop them at once
		// so the radio isn't keyed. Interfaces that key on one line expect
		// the other one low (the AIOC keys on DTR only while RTS is low).
		int bits = TIOCM_RTS | TIOCM_DTR;
		if (ioctl(fd, TIOCMBIC, &bits) < 0) {
			error = errno_text(port + " does not support RTS/DTR control");
			::close(fd);
			fd = -1;
			return false;
		}
		return true;
	}

	bool set_serial(bool on, std::string &error) {
		int bits = method == PttMethod::SerialRts ? TIOCM_RTS : TIOCM_DTR;
		if (ioctl(fd, on ? TIOCMBIS : TIOCMBIC, &bits) < 0) {
			error = errno_text(on ? "cannot key PTT" : "cannot release PTT");
			return false;
		}
		return true;
	}

#ifdef __APPLE__
	bool open_cm108(const std::string &port, std::string &error) {
		for_each_cm108([this, &port](IOHIDDeviceRef dev) {
			if (!hid && (port.empty() || hid_id(dev) == port)) {
				CFRetain(dev);
				hid = dev;
			}
		});
		if (!hid) {
			error = port.empty() ? "no CM108-compatible USB audio interface found" : "PTT device " + port + " not found";
			return false;
		}
		IOReturn r = IOHIDDeviceOpen(hid, kIOHIDOptionsTypeNone);
		if (r != kIOReturnSuccess) {
			char buf[128];
			std::snprintf(buf, sizeof buf, "cannot open PTT device (IOKit error 0x%08x)", r);
			error = buf;
			CFRelease(hid);
			hid = nullptr;
			return false;
		}
		return true;
	}

	bool set_cm108(bool on, std::string &error) {
		// Output report: reserved, GPIO state, GPIO direction mask, reserved.
		// State comes before the mask (Dire Wolf issue 210); the AIOC reads
		// only the state byte, so swapping them keys it on every report.
		uint8_t report[4] = {0, uint8_t(on ? mask : 0), uint8_t(mask), 0};
		IOReturn r = IOHIDDeviceSetReport(hid, kIOHIDReportTypeOutput, 0, report, sizeof report);
		if (r != kIOReturnSuccess) {
			char buf[128];
			std::snprintf(buf, sizeof buf, "cannot %s PTT (IOKit error 0x%08x)", on ? "key" : "release", r);
			error = buf;
			return false;
		}
		return true;
	}

	void close_cm108() {
		if (hid) {
			IOHIDDeviceClose(hid, kIOHIDOptionsTypeNone);
			CFRelease(hid);
			hid = nullptr;
		}
	}
#else
	bool open_cm108(const std::string &port, std::string &error) {
		std::string path = port;
		if (path.empty()) {
			auto ports = cm108_ports();
			if (ports.empty()) {
				error = "no CM108-compatible USB audio interface found";
				return false;
			}
			path = ports.front().id;
		}
		fd = ::open(path.c_str(), O_WRONLY);
		if (fd < 0) {
			error = errno_text("cannot open " + path);
			if (errno == EACCES)
				error += " (needs a udev rule, see README)";
			return false;
		}
		return true;
	}

	bool set_cm108(bool on, std::string &error) {
		// Report ID 0, then reserved, GPIO state, GPIO direction mask, reserved.
		uint8_t report[5] = {0, 0, uint8_t(on ? mask : 0), uint8_t(mask), 0};
		if (::write(fd, report, sizeof report) != ssize_t(sizeof report)) {
			error = errno_text(on ? "cannot key PTT" : "cannot release PTT");
			return false;
		}
		return true;
	}

	void close_cm108() {}
#endif

	bool set(bool on, std::string &error) {
		return method == PttMethod::Cm108 ? set_cm108(on, error) : set_serial(on, error);
	}

	bool is_open() const {
#ifdef __APPLE__
		if (hid)
			return true;
#endif
		return fd >= 0;
	}

	void close() {
		if (is_open() && keyed) {
			std::string ignored;
			set(false, ignored);
		}
		keyed = false;
		close_cm108();
		if (fd >= 0)
			::close(fd);
		fd = -1;
		method = PttMethod::None;
	}
};

Ptt::Ptt() : impl(std::make_unique<Impl>()) {}

Ptt::~Ptt() {
	impl->close();
}

bool Ptt::open(PttMethod method, const std::string &port, int gpio, std::string &error) {
	impl->close();
	if (method == PttMethod::None)
		return true;
	bool ok;
	if (method == PttMethod::Cm108) {
		if (gpio < kCm108MinGpio || gpio > kCm108MaxGpio) {
			error = "CM108 GPIO must be between 1 and 8";
			return false;
		}
		impl->mask = 1 << (gpio - 1);
		ok = impl->open_cm108(port, error);
	} else {
		ok = impl->open_serial(port, error);
	}
	if (!ok)
		return false;
	impl->method = method;
	// Release explicitly: a CM108 pin may still be set from a crashed run.
	if (method == PttMethod::Cm108 && !impl->set(false, error)) {
		impl->close();
		return false;
	}
	return true;
}

void Ptt::close() {
	impl->close();
}

bool Ptt::is_open() const {
	return impl->is_open();
}

bool Ptt::set(bool keyed, std::string &error) {
	if (!impl->is_open()) {
		error = "PTT port is not open";
		return false;
	}
	if (!impl->set(keyed, error))
		return false;
	impl->keyed = keyed;
	return true;
}

bool Ptt::keyed() const {
	return impl->keyed;
}

}
