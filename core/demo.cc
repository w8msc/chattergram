/*
Sample station and conversation for screenshots
*/

#include "demo.hh"

namespace chattergram {

const DemoScene &demo_scene() {
	using K = DemoMessage::Kind;
	static const DemoScene scene{
		"N0CALL",
		"FN42ch",
		"2m",
		145.530,
		"W1TEST",
		"FN42fk",
		"W1TEST de N0CALL: thanks for the QSO, 73 sk",
		{
			{K::Sent, "N0CALL", "Transmitted", "CQ CQ CQ de N0CALL N0CALL pse k", 300},
			{K::Info, "W1TEST", "Received a ping from W1TEST", "", 270},
			{K::Received, "W1TEST", "Received", "N0CALL de W1TEST", 262},
			{K::Sent, "N0CALL", "Transmitted", "W1TEST de N0CALL: copied you fine, grid FN42ch, 5 W from a handheld. k",
				200},
			{K::Received, "W1TEST", "Received",
				"N0CALL de W1TEST: copied you fine too, grid FN42fk. Rig is a mobile at 25 W and a laptop. k", 125},
			{K::Received, "K9DEMO", "Received", "QRZ? de K9DEMO k", 30},
		},
	};
	return scene;
}

}
