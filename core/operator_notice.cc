/*
The operator's responsibility notice shown at first start
*/

#include "operator_notice.hh"

namespace chattergram {

const OperatorNotice &operator_notice() {
	static const OperatorNotice notice{
		"Amateur radio use only",
		"ChatterGram is for licensed amateur radio operators. By using ChatterGram, you confirm that:",
		{
			"You will transmit only as your license and your country's amateur radio rules allow, "
			"including frequencies, power and modes.",
			"You are responsible for every transmission made with this app, including identifying "
			"your station as your rules require.",
			"The app's band presets are a convenience, not a guarantee that a frequency is permitted "
			"where you operate.",
			"The app is experimental and provided as is, without warranty. You use it at your own risk.",
		},
		"Without a call sign, ChatterGram receives only; transmitting stays locked.",
	};
	return notice;
}

std::string operator_notice_text() {
	const OperatorNotice &n = operator_notice();
	std::string text = n.intro + "\n\n";
	for (const std::string &p : n.points)
		text += "• " + p + "\n\n";
	return text + n.closing;
}

}
