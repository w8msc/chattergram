/*
Keeps the computer from going to sleep on its own while ChatterGram runs
*/

#include "keep_awake.hh"

#if defined(__APPLE__)
#include <IOKit/pwr_mgt/IOPMLib.h>
#elif defined(CHATTERGRAM_HAVE_DBUS)
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#endif

namespace chattergram {

namespace {

const char *const kReason = "ChatterGram is listening for messages";

#if defined(CHATTERGRAM_HAVE_DBUS)
const char *const kGnome = "org.gnome.SessionManager";
const char *const kFreedesktop = "org.freedesktop.PowerManagement";
#endif

}

KeepAwake::~KeepAwake() {
	release();
}

bool KeepAwake::set(bool on) {
	if (!on) {
		release();
		return true;
	}
	if (held)
		return true;
#if defined(__APPLE__)
	CFStringRef reason = CFStringCreateWithCString(nullptr, kReason, kCFStringEncodingUTF8);
	IOPMAssertionID assertion = 0;
	IOReturn r = IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleSystemSleep,
		kIOPMAssertionLevelOn, reason, &assertion);
	CFRelease(reason);
	if (r != kIOReturnSuccess)
		return false;
	id = assertion;
	held = true;
	return true;
#elif defined(CHATTERGRAM_HAVE_DBUS)
	QDBusConnection bus = QDBusConnection::sessionBus();
	if (!bus.isConnected())
		return false;
	// GNOME: flag 4 inhibits suspending (automatic suspend on idle), not
	// the screen saver.
	QDBusInterface gnome(kGnome, "/org/gnome/SessionManager", kGnome, bus);
	if (gnome.isValid()) {
		QDBusReply<unsigned> cookie = gnome.call("Inhibit", "ChatterGram", 0u, QString(kReason), 4u);
		if (cookie.isValid()) {
			id = cookie.value();
			service = kGnome;
			held = true;
			return true;
		}
	}
	QDBusInterface pm(kFreedesktop, "/org/freedesktop/PowerManagement/Inhibit",
		"org.freedesktop.PowerManagement.Inhibit", bus);
	if (pm.isValid()) {
		QDBusReply<unsigned> cookie = pm.call("Inhibit", "ChatterGram", QString(kReason));
		if (cookie.isValid()) {
			id = cookie.value();
			service = kFreedesktop;
			held = true;
			return true;
		}
	}
	return false;
#else
	return false;
#endif
}

void KeepAwake::release() {
	if (!held)
		return;
#if defined(__APPLE__)
	IOPMAssertionRelease(id);
#elif defined(CHATTERGRAM_HAVE_DBUS)
	QDBusConnection bus = QDBusConnection::sessionBus();
	if (service == kGnome)
		QDBusInterface(kGnome, "/org/gnome/SessionManager", kGnome, bus).call("Uninhibit", id);
	else
		QDBusInterface(kFreedesktop, "/org/freedesktop/PowerManagement/Inhibit",
			"org.freedesktop.PowerManagement.Inhibit", bus).call("UnInhibit", id);
	service.clear();
#endif
	held = false;
	id = 0;
}

}
