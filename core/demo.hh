/*
Sample station and conversation for screenshots

The desktop app (--demo) and the Android app (built with
--dart-define=CHATTERGRAM_DEMO=true) both load this scene, so their
screenshots show the same QSO. Nothing in it is saved.

The call signs can't belong to anyone: a US call never has a four-letter
suffix, and the K, N and W prefixes are US only. Keep it that way, and name
no real people.
*/

#pragma once

#include <string>
#include <vector>

namespace chattergram {

struct DemoMessage {
	enum class Kind { Received, Sent, Info };
	Kind kind;
	std::string call;
	std::string info; // "Received", "Transmitted", "Received a ping from ..."
	std::string text; // message body, empty for info lines
	int seconds_ago;  // when it arrived, counted back from now
};

struct DemoScene {
	std::string my_call;
	std::string my_grid;
	std::string band;  // ADIF band
	double freq_mhz;
	std::string other_call;
	std::string other_grid;
	std::string draft; // left in the transmit pane
	std::vector<DemoMessage> messages; // oldest first
};

const DemoScene &demo_scene();

}
