/*
VHF/UHF frequency presets per band plan

Every segment comment quotes the plan it comes from.
*/

#include "band_plans.hh"

namespace chattergram {

namespace {

std::vector<FrequencyPreset> run(double first, double step_khz, RadioMode mode, int count = 5) {
	std::vector<FrequencyPreset> v;
	for (int i = 0; i < count; ++i)
		v.push_back({first + i * step_khz / 1000.0, mode});
	return v;
}

std::vector<FrequencyPreset> list(std::initializer_list<double> mhz, RadioMode mode) {
	std::vector<FrequencyPreset> v;
	for (double f : mhz)
		v.push_back({f, mode});
	return v;
}

constexpr RadioMode FM = RadioMode::FM;
constexpr RadioMode USB = RadioMode::USB;

const std::vector<BandPresets> us = {
	// 51.5-51.6 "Simplex (six channels)"; 50.6-50.8 "Nonvoice communications",
	// above 50.62 "Digital (packet) calling".
	{"6m", "FM: 51.50-51.58 simplex; USB: 50.64-50.652, nonvoice segment",
		run(51.50, 20, FM), run(50.640, 3, USB), 20, 3},
	// 145.50-145.80 "Miscellaneous and experimental modes" for both; clear of
	// 145.80-146.00 OSCAR and of 146.52 / 144.200 calling.
	{"2m", "145.50-145.80 miscellaneous and experimental modes",
		run(145.510, 20, FM), run(145.700, 3, USB), 20, 3},
	// 223.52-223.64 "Digital, packet" (223.50 national simplex calling is
	// just below); 222.10-222.15 "Weak-signal CW & SSB", above 222.1 calling.
	{"1.25m", "FM: 223.52-223.64 digital/packet; USB: 222.10-222.15 weak signal",
		run(223.540, 20, FM), run(222.130, 3, USB), 20, 3},
	// 445.00-447.00 "... repeaters and simplex (local option)", next to
	// 446.00 "National simplex frequency"; 432.40-433.00 "Mixed-mode and
	// weak-signal work", above 432.30-432.40 beacons.
	{"70cm", "FM: 446.05-446.15 simplex (local option); USB: 432.50-432.512 mixed-mode",
		run(446.050, 25, FM), run(432.500, 3, USB), 25, 3},
	// 927.075-927.125 "Simplex" (narrowband channels to fit five);
	// 903.100-903.400 "Weak signal", above 903.100 calling.
	{"33cm", "FM: 927.075-927.125 simplex; USB: 903.20-903.212 weak signal",
		run(927.075, 12.5, FM), run(903.200, 3, USB), 12.5, 3},
	// 1294.000-1295.000 "FM simplex" (1294.500 calling); 1296.400-1297.000
	// "General Narrow Band".
	{"23cm", "FM: 1294.05-1294.15 simplex; USB: 1296.45-1296.462 general narrow band",
		run(1294.050, 25, FM), run(1296.450, 3, USB), 25, 3},
	// 2393.750-2394.750 "Experimental"; 2304.10-2304.300 "SSB, CW, digital
	// weak-signal", above 2304.100 calling.
	{"13cm", "FM: 2394.00-2394.10 experimental; USB: 2304.15-2304.162 digital weak signal",
		run(2394.000, 25, FM), run(2304.150, 3, USB), 25, 3},
};

const std::vector<BandPresets> r1 = {
	// 51.410-51.590 "FM/DV Simplex", keeping 40 kHz from 51.510 "FM calling
	// frequency";
	// 50.600-50.700 "Digital communications", above 50.630 DV calling.
	{"6m", "FM: 51.41-51.59 simplex, clear of 51.51 calling; USB: 50.64-50.652 digital communications",
		list({51.410, 51.430, 51.450, 51.470, 51.550}, FM), run(50.640, 3, USB), 20, 3},
	// 70.294-70.500 "FM Channels 12,5 KHz spacing" from 70.3125 "digital
	// communications"; 70.100-70.250 "SSB, Telegraphy, MGM" below 70.154 FT8.
	{"4m", "FM: 70.3125-70.3625 channels; USB: 70.12-70.132 SSB/MGM",
		run(70.3125, 12.5, FM), run(70.120, 3, USB), 12.5, 3},
	// 144.794-144.9625 "MGM Digital Communication", above the 144.800 APRS
	// and 144.8125-144.8625 gateways; 144.600 "Data Centre of activity".
	{"2m", "FM: 144.875-144.925 digital communication; USB: 144.60-144.612 data centre of activity",
		run(144.875, 12.5, FM), run(144.600, 3, USB), 12.5, 3},
	// 433.625-433.775 "Digital communications channels"; 432.100-432.400
	// "MGM, Telegraphy & SSB" between 432.200 SSB centre and 432.350 talkback.
	{"70cm", "FM: 433.625-433.675 digital communications; USB: 432.25-432.262 MGM/SSB",
		run(433.625, 12.5, FM), run(432.250, 3, USB), 12.5, 3},
	// 1298.000-1299.000 "General mixed analogue or digital use 25 KHz spacing
	// channels" RS1..; 1296.150-1296.800 "MGM, Telegraphy & SSB" between
	// 1296.200 narrow band centre and 1296.400 transponder input.
	{"23cm", "FM: 1298.025-1298.125 mixed analogue/digital; USB: 1296.30-1296.312 MGM/SSB",
		run(1298.025, 25, FM), run(1296.300, 3, USB), 25, 3},
	// 2321.000-2322.000 "FM / Digital Voice"; 2320.000-2320.800 all modes,
	// between 2320.200 SSB centre and 2320.750 local beacons.
	{"13cm", "FM: 2321.05-2321.15 FM/DV; USB: 2320.30-2320.312 narrow band",
		run(2321.050, 25, FM), run(2320.300, 3, USB), 25, 3},
};

}

const char *band_plan_name(BandPlan plan) {
	return plan == BandPlan::US ? "US (ARRL)" : "IARU Region 1";
}

const std::vector<BandPresets> &band_plan(BandPlan plan) {
	return plan == BandPlan::US ? us : r1;
}

const BandPresets *band_presets(BandPlan plan, const std::string &band) {
	for (const auto &b : band_plan(plan))
		if (b.band == band)
			return &b;
	return nullptr;
}


const std::vector<RadioChannel> &service_channels(PersonalRadioService service) {
	auto make = [](bool gmrs) {
		std::vector<RadioChannel> v;
		auto ch = [&](int n, double mhz, double tx, double watts, const char *suffix = "") {
			v.push_back({std::to_string(n) + suffix, mhz, tx, watts});
		};
		// 1-7 and 15-22: 462 MHz; 8-14: 467 MHz interstitial, 0.5 W in both services.
		for (int n = 1; n <= 7; ++n)
			ch(n, 462.5625 + 0.025 * (n - 1), 462.5625 + 0.025 * (n - 1), gmrs ? 5 : 2);
		for (int n = 8; n <= 14; ++n)
			ch(n, 467.5625 + 0.025 * (n - 8), 467.5625 + 0.025 * (n - 8), 0.5);
		for (int n = 15; n <= 22; ++n)
			ch(n, 462.5500 + 0.025 * (n - 15), 462.5500 + 0.025 * (n - 15), gmrs ? 50 : 2);
		if (gmrs) {
			for (int n = 15; n <= 22; ++n)
				ch(n, 462.5500 + 0.025 * (n - 15), 467.5500 + 0.025 * (n - 15), 50, "R");
		}
		return v;
	};
	static const std::vector<RadioChannel> frs = make(false), gmrs = make(true);
	return service == PersonalRadioService::GMRS ? gmrs : frs;
}

const RadioChannel *find_channel(PersonalRadioService service, const std::string &name) {
	for (const RadioChannel &c : service_channels(service))
		if (c.name == name)
			return &c;
	return nullptr;
}

}
