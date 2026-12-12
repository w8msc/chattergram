/*
ADIF log writer (.adif files), per ADIF 3.1.8 (https://adif.org/318/ADIF_318.htm)

ChatterGram transmits the COFDM signal of Rattlegram, logged as MODE OFDM. ADIF
3.1.8 lists only RIBBIT_PIX and RIBBIT_SMS as OFDM submodes, so no SUBMODE is
written.

ADIF files are restricted to printable ASCII, so text is transliterated (ü -> u,
ł -> l, ... unknown characters become '?').
*/

#pragma once

#include <ctime>
#include <string>
#include <string_view>
#include <vector>

namespace chattergram {

constexpr const char *kAdifVersion = "3.1.8";

struct AdifRecord {
	std::string call;             // contacted station (required)
	std::string station_callsign; // our call sign on the air
	std::time_t time = 0;         // UTC start (QSO_DATE, TIME_ON)
	std::time_t time_off = 0;     // UTC end (QSO_DATE_OFF, TIME_OFF), 0 = not written
	std::string band;             // ADIF band, e.g. "2m"; empty = derive from freq_mhz
	double freq_mhz = 0;          // radio dial frequency, 0 = unknown;
	                              // dropped if it lies outside `band`
	std::string my_gridsquare;    // our Maidenhead locator, empty = unknown
	std::string gridsquare;       // their Maidenhead locator, empty = unknown
	std::string rst_sent;         // signal report we sent, e.g. "59" or "-10"
	std::string rst_rcvd;         // signal report we received
	std::string comment;          // UTF-8, transliterated on output
};

// Printable ASCII for ADIF String fields; line breaks become spaces.
std::string adif_ascii(std::string_view utf8);

// ADIF Band enumeration value for a frequency, empty if outside the bands.
std::string adif_band(double mhz);

// Amateur VHF and UHF bands (30 MHz - 3 GHz) from the ADIF Band enumeration,
// lowest frequency first.
const std::vector<std::string> &adif_vhf_uhf_bands();

// True if the name is in the ADIF Band enumeration (case insensitive).
bool adif_band_known(std::string_view band);

// True for a 2, 4, 6 or 8 character Maidenhead locator.
bool valid_gridsquare(std::string_view grid);

// The grid square a message reports: the 4 or 6 characters right after the
// word "grid", "grid square" or "gridsquare" (any case, then spaces or a
// colon), e.g. "copied you fine, grid EN82." -> "EN82". Returned in the
// usual form (JO62qm); empty if the message has none.
std::string grid_in_message(std::string_view text);

// True for a general call, text starting with the word CQ ("CQ CQ CQ de
// ...", "cq dx"): sending one starts a new contact, so the other station's
// call is cleared. Used by the desktop and Android apps alike.
bool is_cq_call(std::string_view text);

std::string adif_header(std::string_view program_version, std::time_t now);

std::string adif_record(const AdifRecord &record);

// Appends a record, creating the file (and its directory) with a header if
// it does not exist yet. Returns false and sets error on failure.
bool adif_append(const std::string &path, const AdifRecord &record, std::string_view program_version, std::string &error);

}
