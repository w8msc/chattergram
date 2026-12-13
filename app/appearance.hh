/*
Light / dark mode preference and the fixed-width font
*/

#pragma once

#include <QFont>

#include "settings.hh"

namespace chattergram {

// Applies the preference to the whole application. On macOS (and other
// platforms that honour Qt's color scheme request) the native look switches;
// where the platform ignores the request, e.g. some Linux desktops, the
// Fusion style with a light or dark palette is used instead.
void apply_appearance(Appearance appearance);

// The font for message text: the system's fixed-width font in the size of
// `base`, so that columns and ASCII art line up.
QFont fixed_width_font(QFont base);

}
