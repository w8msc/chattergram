/*
The operator's responsibility notice shown at first start

Desktop and Android show the same text and ask the user to accept it before
the app is used. Declining quits. The accepted version is saved; raising
kOperatorNoticeVersion when the text changes asks everyone again.

Worded for any country: no single licensing authority is named.
*/

#pragma once

#include <string>
#include <vector>

namespace chattergram {

// Raise when the wording changes in substance.
constexpr int kOperatorNoticeVersion = 1;

struct OperatorNotice {
	std::string title;
	std::string intro;
	std::vector<std::string> points; // shown as a bulleted list
	std::string closing;
};

const OperatorNotice &operator_notice();

// The notice as plain text: intro, "• " points and closing, paragraphs
// separated by blank lines. Used where a structured layout isn't available.
std::string operator_notice_text();

}
