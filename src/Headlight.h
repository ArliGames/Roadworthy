#pragma once

#include "BikeLook.h"

// Build 76: the headlight (agreed with Arli, 2026-12-14). The round lamp under the handlebars shines like the power armor lamp: the
// game's own light records, a spotlight of 70 degrees without shadows. Its types are the six of the power armor lamps and the Crosshairs,
// which the game has but doesn't use (build 78 took out the Warped and Nuka-World's Spiral, Arli's choice). They are built and fitted in the
// Modify screen and cost what the power armor lamps cost; once built a type stays hers. Driver.cpp lights the fitted one while she rides
// with a core that has charge, and holding the Pip-Boy button while riding switches it on and off. The glass glows with the type's
// picture (tools\nifsplit\add_headlight.py). Nothing of it is in the save but the co-save's record of these numbers.
namespace Headlight
{
	// saved by number: only ever add at the end. 7 and 8 were the Warped and the Spiral (builds 76 and 77): a save of those builds may
	// still have their bits, which loading drops (Driver.cpp), so a type added later takes 9 on, or bumps the co-save record's version.
	enum Type : std::size_t { kHeadlamp, kBright, kBlue, kPurple, kRedTactical, kVaultBoy, kCrosshairs, kTypes };

	using BikeLook::Need;
	inline constexpr Need kCost[]{ { BikeLook::kAluminum, 1 }, { BikeLook::kCopper, 1 }, { BikeLook::kFiberOptics, 1 } };  // the power armor lamps'
	inline constexpr Need kBrightCost[]{ { BikeLook::kAluminum, 1 }, { BikeLook::kCopper, 1 }, { BikeLook::kFiberOptics, 1 }, { BikeLook::kNuclear, 1 } };
	inline constexpr Need kRedCost[]{ { BikeLook::kAluminum, 1 }, { BikeLook::kCopper, 1 }, { BikeLook::kFiberOptics, 1 }, { BikeLook::kCircuitry, 1 } };

	struct Kind
	{
		const char*           name;
		std::uint32_t         light;  // its LIGH record in Fallout4.esm, or in Roadworthy.esp when ours
		bool                  ours;
		const char*           glow;   // its glowing glass in the bike mesh
		std::span<const Need> cost;   // to build it
	};

	inline constexpr Kind kKinds[]{
		{ "Headlamp", 0x0013A141, false, "MC_LampGlowHeadlamp", {} },         // PAT45HeadlampLight: on the bike from the start
		{ "Bright", 0x0019CC3F, false, "MC_LampGlowBright", kBrightCost },
		{ "Blue", 0x001A5D28, false, "MC_LampGlowBlue", kCost },
		{ "Purple", 0x001A5D29, false, "MC_LampGlowPurple", kCost },
		{ "Red Tactical", 0x0019CC42, false, "MC_LampGlowRedTactical", kRedCost },
		{ "Vault Boy", 0x0019CC41, false, "MC_LampGlowVaultBoy", kCost },
		{ "Crosshairs", 0x0019CC40, false, "MC_LampGlowCrosshairs", kCost },  // the game's, never used: the cost of the coloured ones
	};
	static_assert(std::size(kKinds) == kTypes);  // a type's number is its line in the list
	inline constexpr std::size_t kMostNeeds = 4;
	static_assert(kMostNeeds + 1 <= BikeLook::kMostNeeds);  // and Science! under them

	// every type but the first needs Science! (rank 1, the record Science01), as the power armor lamps do
	inline constexpr std::uint32_t kSciencePerk = 0x000264D9;
	constexpr bool                 NeedsScience(std::size_t a_type) { return a_type != kHeadlamp; }

	// The Modify screen runs on the game's helper threads, the light is made on the main thread.
	inline std::atomic<std::size_t>   fitted{ kHeadlamp };
	inline std::atomic<std::uint32_t> built{ 1u << kHeadlamp };  // one bit per type
	inline std::atomic<bool>          on{ true };                // the switch, held while riding

	// the type that is lit: the fitted one, or the first if it isn't one of the list
	inline std::size_t Lit() { return fitted < kTypes ? fitted.load() : kHeadlamp; }

	// what fitting it costs now: nothing for one that is hers
	inline std::span<const Need> PriceOf(std::size_t a_type)
	{
		return a_type >= kTypes || (built & (1u << a_type)) || fitted == a_type ? std::span<const Need>{} : kKinds[a_type].cost;
	}

	inline void Reset()
	{
		fitted = kHeadlamp;
		built = 1u << kHeadlamp;
		on = true;
	}
}
