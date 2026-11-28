/*
Sanity checks for the band plan presets
*/

#include <cmath>
#include <cstdio>
#include <set>

#include "adif.hh"
#include "band_plans.hh"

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

// Frequencies the plans reserve for something else (calling, APRS, beacons,
// weak-signal digital modes) that presets must keep clear of.
const double us_avoid[] = {50.125, 50.313, 50.318, 50.62, 52.525, 52.54, 144.174, 144.200, 146.52,
	222.100, 223.50, 432.100, 432.174, 446.000, 902.100, 903.100, 927.500, 1294.500, 1296.100, 2304.100};
const double r1_avoid[] = {50.313, 50.630, 51.510, 70.154, 70.200, 70.450, 144.174, 144.300, 144.800,
	145.375, 145.500, 432.174, 432.200, 432.500, 433.450, 433.500, 1296.174, 1296.200, 1297.500, 1297.725, 2320.200};

void check_plan(BandPlan plan, const double *avoid, size_t navoid) {
	const char *name = band_plan_name(plan);
	double last_band_low = 0;
	for (const auto &b : band_plan(plan)) {
		CHECK(adif_band_known(b.band), "%s %s not an ADIF band", name, b.band.c_str());
		CHECK(b.fm.size() == 5 && b.usb.size() == 5, "%s %s: %zu FM, %zu USB", name, b.band.c_str(), b.fm.size(), b.usb.size());
		std::set<long> seen;
		auto check_presets = [&](const std::vector<FrequencyPreset> &v, RadioMode mode, double step, bool uniform) {
			for (size_t i = 0; i < v.size(); ++i) {
				const auto &p = v[i];
				CHECK(p.mode == mode, "%s %s: wrong mode", name, b.band.c_str());
				CHECK(adif_band(p.mhz) == b.band, "%s %s: %.4f outside band", name, b.band.c_str(), p.mhz);
				// Highest RF the signal reaches: FM ~ +/-6 kHz, USB dial + 2.3 kHz.
				double top = p.mhz + (mode == RadioMode::FM ? 0.006 : 0.0023);
				double bottom = p.mhz - (mode == RadioMode::FM ? 0.006 : 0.0);
				CHECK(adif_band(top) == b.band && adif_band(bottom) == b.band, "%s %s: %.4f signal leaves band", name, b.band.c_str(), p.mhz);
				CHECK(seen.insert(std::lround(p.mhz * 1e4)).second, "%s %s: duplicate %.4f", name, b.band.c_str(), p.mhz);
				if (i > 0) {
					double d = (p.mhz - v[i - 1].mhz) * 1000;
					CHECK(d > 0, "%s %s: not ascending", name, b.band.c_str());
					if (uniform)
						CHECK(std::fabs(d - step) < 1e-6, "%s %s: step %.3f kHz, expected %.3f", name, b.band.c_str(), d, step);
					else
						CHECK(d >= step - 1e-6, "%s %s: step %.3f kHz below %.3f", name, b.band.c_str(), d, step);
				}
				for (size_t k = 0; k < navoid; ++k) {
					// FM: keep a full channel step away. USB: the occupied
					// 0.7-2.3 kHz above the dial must stay 1.5 kHz clear.
					double lo = mode == RadioMode::FM ? p.mhz - step / 1000 : p.mhz + 0.0007 - 0.0015;
					double hi = mode == RadioMode::FM ? p.mhz + step / 1000 : p.mhz + 0.0023 + 0.0015;
					CHECK(avoid[k] <= lo + 1e-9 || avoid[k] >= hi - 1e-9, "%s %s: %.4f too close to %.4f", name, b.band.c_str(), p.mhz, avoid[k]);
				}
			}
		};
		bool r1_6m_fm = plan == BandPlan::IARU_R1 && b.band == "6m";
		check_presets(b.fm, RadioMode::FM, b.fm_step_khz, !r1_6m_fm);
		check_presets(b.usb, RadioMode::USB, b.usb_step_khz, true);
		double low = std::min(b.fm.front().mhz, b.usb.front().mhz);
		CHECK(low > last_band_low, "%s: bands not in ascending order at %s", name, b.band.c_str());
		last_band_low = low;
		CHECK(band_presets(plan, b.band) == &b, "%s %s: lookup failed", name, b.band.c_str());
	}
	CHECK(band_presets(plan, "20m") == nullptr, "%s: HF band has presets", name);
}

}

int main() {
	check_plan(BandPlan::US, us_avoid, sizeof(us_avoid) / sizeof(*us_avoid));
	check_plan(BandPlan::IARU_R1, r1_avoid, sizeof(r1_avoid) / sizeof(*r1_avoid));
	CHECK(band_presets(BandPlan::US, "4m") == nullptr, "4m is not a US band");
	CHECK(band_presets(BandPlan::IARU_R1, "1.25m") == nullptr, "1.25m is not a Region 1 band");
	// FRS and GMRS channels.
	const auto &frs = service_channels(PersonalRadioService::FRS);
	const auto &gmrs = service_channels(PersonalRadioService::GMRS);
	CHECK(frs.size() == 22 && gmrs.size() == 30, "%zu FRS, %zu GMRS channels", frs.size(), gmrs.size());
	auto near = [](double a, double b) { return std::fabs(a - b) < 1e-6; };
	auto at = [&](PersonalRadioService s, const char *name) { return find_channel(s, name); };
	CHECK(near(at(PersonalRadioService::FRS, "1")->mhz, 462.5625), "FRS 1");
	CHECK(near(at(PersonalRadioService::FRS, "7")->mhz, 462.7125), "FRS 7");
	CHECK(near(at(PersonalRadioService::FRS, "8")->mhz, 467.5625) && at(PersonalRadioService::FRS, "8")->max_watts == 0.5, "FRS 8");
	CHECK(near(at(PersonalRadioService::FRS, "14")->mhz, 467.7125), "FRS 14");
	CHECK(near(at(PersonalRadioService::FRS, "15")->mhz, 462.5500) && at(PersonalRadioService::FRS, "15")->max_watts == 2, "FRS 15");
	CHECK(near(at(PersonalRadioService::FRS, "22")->mhz, 462.7250), "FRS 22");
	CHECK(at(PersonalRadioService::FRS, "15R") == nullptr, "FRS has no repeater channels");
	CHECK(at(PersonalRadioService::GMRS, "1")->max_watts == 5 && at(PersonalRadioService::GMRS, "22")->max_watts == 50, "GMRS power");
	const RadioChannel *r = at(PersonalRadioService::GMRS, "20R");
	CHECK(r && near(r->mhz, 462.6750) && near(r->tx_mhz, 467.6750), "GMRS 20R");
	for (const RadioChannel &c : gmrs)
		CHECK(c.name.back() == 'R' ? near(c.tx_mhz - c.mhz, 5) : near(c.tx_mhz, c.mhz), "GMRS %s offset", c.name.c_str());

	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
