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
	// Every US preset is open to US amateurs (47 CFR 97.301): FM channel or
	// USB signal (dial + 0.7 to 2.3 kHz) inside a US allocation. Region 1
	// has bands that aren't (4 m, parts of 13 cm), which is why the apps
	// offer only the US plan for now.
	struct Range { double lo, hi; };
	const Range us[] = {{50, 54}, {144, 148}, {222, 225}, {420, 450}, {902, 928}, {1240, 1300},
		{2300, 2310}, {2390, 2450}};
	for (const BandPresets &b : band_plan(BandPlan::US)) {
		for (const auto *list : {&b.fm, &b.usb}) {
			for (const FrequencyPreset &p : *list) {
				double lo = p.mode == RadioMode::FM ? p.mhz - 0.006 : p.mhz + 0.0007;
				double hi = p.mode == RadioMode::FM ? p.mhz + 0.006 : p.mhz + 0.0023;
				bool inside = false;
				for (const Range &r : us)
					inside |= lo >= r.lo && hi <= r.hi;
				CHECK(inside, "US %s preset %.4f MHz outside US amateur allocations", b.band.c_str(), p.mhz);
			}
		}
	}
	bool r1_outside = false;
	for (const BandPresets &b : band_plan(BandPlan::IARU_R1))
		r1_outside |= b.band == "4m";
	CHECK(r1_outside, "Region 1 plan lost its 4 m band (update the note above)");

	std::printf("%d/%d checks passed\n", checks - failures, checks);
	return failures ? 1 : 0;
}
