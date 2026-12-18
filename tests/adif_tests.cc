/*
ADIF writer tests
*/

#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "adif.hh"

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

// Every <NAME:N>value must have exactly N bytes of printable ASCII.
bool lengths_consistent(const std::string &adi) {
	std::regex spec("<([A-Za-z_]+):([0-9]+)>");
	for (auto it = std::sregex_iterator(adi.begin(), adi.end(), spec); it != std::sregex_iterator(); ++it) {
		size_t len = std::stoul((*it)[2]);
		size_t start = it->position() + it->length();
		if (start + len > adi.size())
			return false;
		for (size_t i = start; i < start + len; ++i)
			if (adi[i] < 32 || adi[i] > 126)
				return false;
	}
	return true;
}

}

int main() {
	CHECK(adif_ascii("plain text 73!") == "plain text 73!", "ascii changed");
	CHECK(adif_ascii("Grüße aus Łódź – Ærø ﬁ 😀") == "Grusse aus Lodz - AEro ? ?",
		"got '%s'", adif_ascii("Grüße aus Łódź – Ærø ﬁ 😀").c_str());
	CHECK(adif_ascii("Zażółć gęślą jaźń") == "Zazolc gesla jazn", "polish: '%s'", adif_ascii("Zażółć gęślą jaźń").c_str());
	CHECK(adif_ascii("line one\r\nline two\n") == "line one line two", "newlines: '%s'", adif_ascii("line one\r\nline two\n").c_str());
	CHECK(adif_ascii("bad \xC3 byte") == "bad ? byte", "invalid utf-8: '%s'", adif_ascii("bad \xC3 byte").c_str());
	CHECK(adif_ascii("e\xCC\x81") == "e", "combining accent not dropped");

	CHECK(adif_band(14.070) == "20m", "20m");
	CHECK(adif_band(7.0) == "40m" && adif_band(29.7) == "10m" && adif_band(145.5) == "2m", "band edges");
	CHECK(adif_band(11.0).empty(), "11 MHz has no band");

	CHECK(valid_gridsquare("JO62") && valid_gridsquare("jo62qm") && valid_gridsquare("FN31pr42"), "valid grids");
	CHECK(!valid_gridsquare("JO6") && !valid_gridsquare("ZZ99") && !valid_gridsquare("JO62QZ"), "invalid grids");

	// Grid squares reported in messages (shared by the desktop and Android).
	const std::pair<const char *, const char *> found[] = {
		{"W8MSC de W8MSC: copied you fine at 21:30Z, grid EN82.", "EN82"},
		{"GRID SQUARE fn31PR, 73", "FN31pr"},
		{"gridsquare: jo62", "JO62"},
		{"my Grid  EN82qm and more", "EN82qm"},
		{"grid ZZ99, gridsquare EN82", "EN82"}, // first valid one
	};
	for (const auto &[text, grid] : found)
		CHECK(grid_in_message(text) == grid, "'%s' -> '%s'", text, grid_in_message(text).c_str());
	for (const char *text : {"no grid here", "grid EN8", "grid EN82q", "gridlock EN82", "EN82 grid",
			 "my grid is EN82", "subgrid EN82", "grid EN82qm42", ""})
		CHECK(grid_in_message(text).empty(), "'%s' -> '%s'", text, grid_in_message(text).c_str());

	for (const char *t : {"CQ CQ CQ de W8MSC W8MSC pse k", "cq dx", "  CQ", "CQ,CQ de N0CALL"})
		CHECK(is_cq_call(t), "not a CQ: '%s'", t);
	for (const char *t : {"W8MSC de W1TEST CQ?", "CQD", "QCQ", "CQ_X", "CQ\xc3\xa9", "C", "", "W1TEST de W8MSC: thanks, 73!"})
		CHECK(!is_cq_call(t), "taken as a CQ: '%s'", t);

	AdifRecord r;
	r.call = "DL1ABC";
	r.station_callsign = "N0CALL";
	r.time = 1795770123; // 2026-11-27 09:02:03 UTC
	r.freq_mhz = 14.07;
	r.my_gridsquare = "FN31";
	r.comment = "RX: Grüße <EOR> test";
	std::string rec = adif_record(r);
	CHECK(rec.find("<CALL:6>DL1ABC") != std::string::npos, "call: %s", rec.c_str());
	CHECK(rec.find("<QSO_DATE:8>20261127") != std::string::npos, "date: %s", rec.c_str());
	CHECK(rec.find("<TIME_ON:6>090203") != std::string::npos, "time: %s", rec.c_str());
	CHECK(rec.find("<MODE:4>OFDM") != std::string::npos, "mode: %s", rec.c_str());
	CHECK(rec.find("SUBMODE") == std::string::npos, "unexpected submode");
	CHECK(rec.find("<FREQ:5>14.07") != std::string::npos && rec.find("<BAND:3>20m") != std::string::npos, "freq/band: %s", rec.c_str());
	CHECK(rec.find("<STATION_CALLSIGN:6>N0CALL") != std::string::npos, "station: %s", rec.c_str());
	CHECK(rec.find("<MY_GRIDSQUARE:4>FN31") != std::string::npos, "grid: %s", rec.c_str());
	// "<EOR>" inside the comment is harmless because the length covers it.
	CHECK(rec.find("<COMMENT:21>RX: Grusse <EOR> test") != std::string::npos, "comment: %s", rec.c_str());
	CHECK(rec.size() > 6 && rec.compare(rec.size() - 6, 6, "<EOR>\n") == 0, "record terminator");
	CHECK(lengths_consistent(rec), "length mismatch: %s", rec.c_str());

	CHECK(rec.find("TIME_OFF") == std::string::npos, "TIME_OFF without end time");
	// QSO across midnight UTC: 23:58:30 to 00:03:10 next day.
	{
		AdifRecord q = r;
		q.time = 1795823910;     // 2026-11-27 23:58:30 UTC
		q.time_off = 1795824190; // 2026-11-28 00:03:10 UTC
		std::string qr = adif_record(q);
		CHECK(qr.find("<QSO_DATE:8>20261127 <TIME_ON:6>235830 <QSO_DATE_OFF:8>20261128 <TIME_OFF:6>000310") != std::string::npos,
			"qso times: %s", qr.c_str());
		CHECK(lengths_consistent(qr), "qso length mismatch");
		CHECK(qr.find("RST_") == std::string::npos && qr.find("<GRIDSQUARE") == std::string::npos, "empty fields written");
		q.rst_sent = "59";
		q.rst_rcvd = "-12";
		q.gridsquare = "JO62qm";
		qr = adif_record(q);
		CHECK(qr.find("<GRIDSQUARE:6>JO62qm <RST_SENT:2>59 <RST_RCVD:3>-12") != std::string::npos, "rst/grid: %s", qr.c_str());
		q.gridsquare = "XX99";
		CHECK(adif_record(q).find("<GRIDSQUARE") == std::string::npos, "invalid grid written");
	}

	r.freq_mhz = 0;
	r.my_gridsquare = "nonsense";
	rec = adif_record(r);
	CHECK(rec.find("FREQ") == std::string::npos && rec.find("BAND") == std::string::npos
		&& rec.find("MY_GRIDSQUARE") == std::string::npos, "optional fields written: %s", rec.c_str());

	const auto &vu = adif_vhf_uhf_bands();
	CHECK((vu == std::vector<std::string>{"8m", "6m", "5m", "4m", "2m", "1.25m", "70cm", "33cm", "23cm", "13cm"}),
		"vhf/uhf list has %zu bands", vu.size());
	CHECK(adif_band_known("2m") && adif_band_known("70CM") && !adif_band_known("3m"), "band names");

	// Band chosen, frequency inside it: both written.
	r.band = "2m";
	r.freq_mhz = 145.5;
	rec = adif_record(r);
	CHECK(rec.find("<FREQ:5>145.5") != std::string::npos && rec.find("<BAND:2>2m") != std::string::npos, "2m+freq: %s", rec.c_str());
	// Band chosen, stale frequency from another band: only the band.
	r.band = "70CM";
	rec = adif_record(r);
	CHECK(rec.find("FREQ") == std::string::npos && rec.find("<BAND:4>70cm") != std::string::npos, "stale freq: %s", rec.c_str());
	// Band chosen, no frequency.
	r.freq_mhz = 0;
	r.band = "6m";
	rec = adif_record(r);
	CHECK(rec.find("<BAND:2>6m") != std::string::npos && rec.find("FREQ") == std::string::npos, "band only: %s", rec.c_str());
	// Unknown band name is not written.
	r.band = "11m";
	rec = adif_record(r);
	CHECK(rec.find("BAND") == std::string::npos, "unknown band written: %s", rec.c_str());
	r.band.clear();

	std::string path = "adif_test_dir/test.adif";
	std::remove(path.c_str());
	std::string err;
	CHECK(adif_append(path, r, "1.19", err), "append 1: %s", err.c_str());
	r.call = "PING1";
	CHECK(adif_append(path, r, "1.19", err), "append 2: %s", err.c_str());
	std::ifstream in(path);
	std::stringstream ss;
	ss << in.rdbuf();
	std::string file = ss.str();
	CHECK(file.find("<ADIF_VER:5>3.1.8") != std::string::npos && file.find("<PROGRAMID:11>ChatterGram") != std::string::npos
		&& file.find("<PROGRAMVERSION:4>1.19") != std::string::npos, "header fields: %s", file.c_str());
	CHECK(file[0] != '<', "header must not start with '<'");
	size_t eoh = file.find("<EOH>");
	CHECK(eoh != std::string::npos && file.find("<EOH>", eoh + 1) == std::string::npos, "exactly one header");
	std::regex ts("<CREATED_TIMESTAMP:15>[0-9]{8} [0-9]{6}");
	CHECK(std::regex_search(file, ts), "created timestamp format");
	size_t records = 0;
	// Count real terminators only; the comment contains a literal "<EOR>".
	for (size_t p = file.find("<EOR>\n"); p != std::string::npos; p = file.find("<EOR>\n", p + 1))
		++records;
	CHECK(records == 2, "%zu records", records);
	CHECK(lengths_consistent(file), "file length mismatch");
	std::remove(path.c_str());
	std::remove("adif_test_dir");

	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
