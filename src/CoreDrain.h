#pragma once
#include <algorithm>
#include <cstdint>

// How much of a fusion core riding uses, in percent (100 = a whole core). Numbers only, tested by tools\simtest\coredrain.cpp; Driver.cpp UpdateCore
// asks each frame.
// Build 207 (Arli): twice as much as before, which was far less than power armor takes. The game's own numbers for that: 3 % a minute running, and
// 0.05 % for every action point used, about 32 % a minute sprinting. The tape's Low, half of it, is what Normal was up to build 206. A factor here and
// not new numbers in the ini: players' inis have the old ones written in.
namespace CoreDrain
{
	inline constexpr float kNormal = 2.0f;

	// The player's own value by which the game multiplies what power armor takes from a core (988320): 1 as it comes, less with the perk Nuclear
	// Physicist and the Repair bobblehead. The same for the bike; it's only read, so whatever else changes it (the Unofficial Patch, other mods) counts too.
	inline constexpr std::uint32_t kHerValue = 0x0015A8B2;  // PABatteryDamageRate (Fallout4.esm)

	constexpr float Hers(float a_value) { return a_value > 0.0f ? a_value : 0.0f; }  // below 0 nothing is used, as the game does it

	struct Rates
	{
		float idlePctPerMin, throttlePctPerMin, pctPerKm;  // [Core] in the ini
	};

	// a_engine: a pre-war one uses less (BikeWear::CoreUse); a_tape: "Fusion Core Use" (Holotape::CoreUse); a_hers: her value above
	constexpr float Used(const Rates& a_rates, float a_seconds, float a_throttle, float a_km, float a_engine, float a_tape, float a_hers)
	{
		return (a_seconds / 60.0f * (a_rates.idlePctPerMin + a_throttle * a_rates.throttlePctPerMin) + a_km * a_rates.pctPerKm) * kNormal * a_engine * a_tape * Hers(a_hers);
	}
}
