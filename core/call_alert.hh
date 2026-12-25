/*
The call-sign alert: a short chime when a received message names the
operator's own call sign. Shared by the desktop and Android apps.
*/

#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace chattergram {

// True if `text` names `call` as a whole word, ignoring case: "W8MSC de
// W1TEST", "w8msc: 73", and the portable, mobile and prefixed forms
// "W8MSC/P", "W8MSC/M", "VE3/W8MSC". "KW8MSC" or "W8MSCX" don't count.
// An empty call never matches. A call with a slash (W8MSC/P) is
// matched by its base call (header_call_sign), with the same variants.
bool message_names_call(std::string_view text, std::string_view call);

// The chime, about 0.6 s of 16-bit audio at `rate` Hz with `channels`
// interleaved channels, at a moderate level (peak about a third of full
// scale). Generated rather than loaded, so there is no sound file.
std::vector<int16_t> call_alert_sound(int rate, int channels);

}
