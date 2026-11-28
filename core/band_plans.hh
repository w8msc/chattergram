/*
VHF/UHF frequency presets per band plan

Sources (fetched 2026-11-27):
	US: ARRL band plan, https://www.arrl.org/band-plan
	IARU Region 1: VHF band plan (Dec 2020) and UHF band plan (Dec 2020),
	https://www.iaru-r1.org/about-us/committees-and-working-groups/vhf-uhf-shf-committee-c5/vhf-up-bandplanning/

Presets sit in segments the plan labels for data, digital or experimental
use where one exists, and avoid calling frequencies, APRS, beacons, FT8
and repeater sub-bands. FM presets follow the band's channel step; USB
presets are dial frequencies 3 kHz apart (a 1.6 kHz Rattlegram signal at
the default 1500 Hz carrier occupies dial + 0.7 to 2.3 kHz).

Local coordination always takes precedence; these are starting points.
*/

#pragma once

#include <string>
#include <vector>

namespace chattergram {

enum class BandPlan { US, IARU_R1 };

enum class RadioMode { FM, USB };

struct FrequencyPreset {
	double mhz;     // FM channel or USB dial frequency
	RadioMode mode;
};

struct BandPresets {
	std::string band;   // ADIF band name, e.g. "2m"
	std::string segment; // where the presets are, quoted from the plan
	std::vector<FrequencyPreset> fm;
	std::vector<FrequencyPreset> usb;
	double fm_step_khz;
	double usb_step_khz;
};

const char *band_plan_name(BandPlan plan);

// Bands of the plan, lowest frequency first, each with 5 FM and 5 USB presets.
const std::vector<BandPresets> &band_plan(BandPlan plan);

// Presets for one band, or nullptr if the plan has none for it.
const BandPresets *band_presets(BandPlan plan, const std::string &band);

// FRS and GMRS channels (US, 47 CFR Part 95: FRS 95.563/95.567, GMRS
// 95.1763/95.1767). Channels 1-22 are shared by both services; GMRS adds
// repeater channels 15R-22R, which listen on channel 15-22 and transmit
// 5 MHz higher.
enum class PersonalRadioService { FRS, GMRS };

struct RadioChannel {
	std::string name; // "1".."22", "15R".."22R"
	double mhz;       // receive frequency, and transmit on simplex channels
	double tx_mhz;    // transmit frequency (differs on repeater channels)
	double max_watts; // effective radiated power limit
};

const std::vector<RadioChannel> &service_channels(PersonalRadioService service);

// The channel with this name, or nullptr.
const RadioChannel *find_channel(PersonalRadioService service, const std::string &name);

}
