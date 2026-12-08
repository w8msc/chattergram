/*
Keeps the computer from going to sleep on its own while ChatterGram runs

A sleeping computer stops all audio, and USB radio interfaces (AIOC,
Digirig) don't always come back cleanly, so messages would be missed. This
holds off idle system sleep only: the screen saver and display sleep still
work, and sleeping on request (menu, lid) is not blocked.

macOS: an IOKit power assertion. Linux: the desktop's session manager over
D-Bus (GNOME, or the freedesktop PowerManagement interface of KDE, Xfce and
others) when Qt DBus is available. Elsewhere it does nothing.
*/

#pragma once

#include <QString>

namespace chattergram {

class KeepAwake {
public:
	KeepAwake() = default;
	~KeepAwake();
	KeepAwake(const KeepAwake &) = delete;
	KeepAwake &operator=(const KeepAwake &) = delete;

	// Returns false if holding it off is not supported or was refused.
	bool set(bool on);

	bool active() const { return held; }

private:
	void release();

	bool held = false;
	unsigned id = 0;          // macOS assertion or D-Bus cookie
	QString service;          // Linux: which D-Bus service gave the cookie
};

}
