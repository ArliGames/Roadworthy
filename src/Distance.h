#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

// Build 225 (Arli, 2026-12-28): the distance ridden is counted, and at some distances she gets a perk, a hidden surprise: only a note in the corner of
// the screen, and the perk in the Pip-Boy (RidePerks.cpp). Nothing tells beforehand. Everyone starts at zero: up to build 224 nothing counted it.
// Build 235: at 20 and 50 miles instead of 50 and 150: in normal play about one mile is ridden in an hour, so the second took some 135 hours.
// Numbers only; tested by tools\simtest\distance.cpp.
namespace Distance
{
	// saved by number, a bit each (co-save record DIST): only ever add at the end
	enum Perk : std::size_t { kRoadside, kRolling, kPerks };

	struct Kind
	{
		const char* name;
		double      miles;
		const char* note;   // in the corner of the screen as she gets it
		const char* about;  // in the Pip-Boy
	};
	inline constexpr std::array<Kind, kPerks> kKinds{ {
		{ "Roadside Assistance", 20.0, "New perk: Roadside Assistance. Emergency Recovery is ready again in half the time",
			"You've ridden your motorcycle for 20 miles. Emergency Recovery is ready again in half the time." },
		{ "Rolling Stone", 50.0, "New perk: Rolling Stone. Riding wears your wheels half as fast",
			"You've ridden your motorcycle for 50 miles. Riding wears its wheels half as fast." },
	} };

	inline constexpr double kMetresPerMile = 1609.344;
	// Build 246 (a player's wish; Arli: "a lot quicker but only if you aren't on Survival"): 2 hours of the game's time, on Survival the 24 of build 133. The perk halves both
	inline constexpr int    kRecoveryHours = 2, kRecoveryHoursSurvival = 24;
	inline constexpr float  kWheelsWithPerk = 2.0f;  // times as far on a set of wheels

	struct Saved
	{
		double        metres{ 0.0 };
		std::uint32_t had{ 0 };
		std::uint32_t spare{ 0 };
	};
	static_assert(sizeof(Saved) == 16);

	inline std::atomic<double>        metres{ 0.0 };  // ridden in all; the game's main thread adds to it
	inline std::atomic<std::uint32_t> had{ 0 };       // the perks she has; the Pip-Boy and the holotape ask from other threads

	inline bool   Has(Perk a_perk) { return had >> a_perk & 1u; }
	inline double Miles() { return metres / kMetresPerMile; }

	// what was ridden in this frame: with a wheel on the ground, forwards or backwards. The perk she gets by it; kPerks = none
	inline Perk Ride(float a_speedMS, float a_dt)
	{
		const double step = std::abs(static_cast<double>(a_speedMS)) * a_dt;
		if (!(step >= 0.0 && step < 1000.0)) {  // not a number, or no frame's worth
			return kPerks;
		}
		metres = metres + step;
		for (std::size_t i = 0; i < kPerks; ++i) {
			if (!(had >> i & 1u) && Miles() >= kKinds[i].miles) {
				had |= 1u << i;
				return static_cast<Perk>(i);  // another one, if it were due as well, comes in the next frame
			}
		}
		return kPerks;
	}

	inline int   RecoveryHours(bool a_survival)
	{
		const int hours = a_survival ? kRecoveryHoursSurvival : kRecoveryHours;
		return Has(kRoadside) ? hours / 2 : hours;
	}
	inline float WheelLife() { return Has(kRolling) ? kWheelsWithPerk : 1.0f; }

	inline Saved ToSave() { return { metres, had, 0 }; }
	inline void  Restore(const Saved& a_saved)  // nothing saved, or nonsense: from zero. Perks that only a later version knows are kept
	{
		metres = std::isfinite(a_saved.metres) && a_saved.metres > 0.0 ? a_saved.metres : 0.0;
		had = a_saved.had;
	}
}
