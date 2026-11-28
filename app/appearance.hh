/*
Light / dark mode preference
*/

#pragma once

#include "settings.hh"

namespace chattergram {

// Applies the preference to the whole application. On macOS (and other
// platforms that honour Qt's color scheme request) the native look switches;
// where the platform ignores the request, e.g. some Linux desktops, the
// Fusion style with a light or dark palette is used instead.
void apply_appearance(Appearance appearance);

}
