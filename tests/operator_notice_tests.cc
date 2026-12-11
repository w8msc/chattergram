/*
Checks for the operator's responsibility notice
*/

#include <cstdio>
#include <string>

#include "operator_notice.hh"

using namespace chattergram;

namespace {

int failures = 0, checks = 0;

#define CHECK(cond, ...) do { \
	++checks; \
	if (!(cond)) { \
		++failures; \
		std::fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
		std::fprintf(stderr, __VA_ARGS__); \
		std::fputc('\n', stderr); \
	} \
} while (0)

}

int main() {
	const OperatorNotice &n = operator_notice();
	CHECK(kOperatorNoticeVersion >= 1, "version %d", kOperatorNoticeVersion);
	CHECK(!n.title.empty() && !n.intro.empty() && !n.closing.empty(), "empty part");
	CHECK(n.points.size() == 4, "%zu points", n.points.size());

	const std::string text = operator_notice_text();
	CHECK(text.find(n.intro) == 0, "text does not start with the intro");
	for (const std::string &p : n.points)
		CHECK(text.find("• " + p) != std::string::npos, "point missing: %s", p.c_str());
	CHECK(text.size() >= n.closing.size() && text.compare(text.size() - n.closing.size(), std::string::npos, n.closing) == 0,
		"text does not end with the closing");

	// Used outside the US too: name no single country's authority or rules.
	std::string all = n.title + text;
	for (const char *word : {"FCC", "Part 97", "97.", "ARRL", "Ofcom", "license class"})
		CHECK(all.find(word) == std::string::npos, "country-specific wording: %s", word);

	std::printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
