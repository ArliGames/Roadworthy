#pragma once

#include "BikeLook.h"
#include "BikeWear.h"
#include "Perks.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

// Build 226 (agreed with Arli, 2026-12-28): the third slot of a part, Misc, as power armor's pieces have one: each mod is made after one of the game's, asks for the perk that
// one asks for and does one thing. One at a time on a part; one that was built stays hers, so changing between them is free. A broken part's mod doesn't work
// until the part is repaired. Numbers only (tools\simtest\mods.cpp); what each does is at its place in Driver.cpp (Injector.h).
namespace Mods
{
	using BikeLook::Need;

	// saved by number, and as bits (PartsSave.h): only ever add at the end, eight at most
	enum Mod : std::uint8_t { kNone, kJetInjector, kMedicPump, kExplosiveShielding, kMuffledExhaust, kCalibratedShocks, kKineticDynamo, kMods };  // all but the first: build 227

	// Jet Injector: after the game's Medic Pump, with a chem she has to bring herself; less to ask for, as it has its price in every use
	inline constexpr Need kJetInjectorCost[]{ { BikeLook::kAluminum, 4 }, { BikeLook::kAdhesive, 4 }, { BikeLook::kRubber, 2 }, { BikeLook::kCircuitry, 2 } };
	// the others cost what the game asks for the T-45's (tools\upgrades\pa_mods.py), with its perks; the exhaust, which power armor has none of, is packed with
	// fiberglass, for the perk of the armor's Muffled
	inline constexpr Need kMedicPumpCost[]{ { BikeLook::kAntiseptic, 6 }, { BikeLook::kAdhesive, 5 }, { BikeLook::kAluminum, 4 }, { BikeLook::kCircuitry, 2 } };
	inline constexpr Need kExplosiveShieldingCost[]{ { BikeLook::kCeramic, 4 }, { BikeLook::kAdhesive, 4 }, { BikeLook::kAluminum, 2 } };
	inline constexpr Need kMuffledExhaustCost[]{ { BikeLook::kFiberglass, 5 }, { BikeLook::kSteel, 4 }, { BikeLook::kAdhesive, 4 } };
	inline constexpr Need kCalibratedShocksCost[]{ { BikeLook::kAluminum, 5 }, { BikeLook::kFiberglass, 4 }, { BikeLook::kAdhesive, 2 } };
	inline constexpr Need kKineticDynamoCost[]{ { BikeLook::kAdhesive, 5 }, { BikeLook::kRubber, 4 }, { BikeLook::kCeramic, 4 }, { BikeLook::kAluminum, 4 } };

	struct Kind
	{
		const char*           name;
		std::size_t           part;
		std::span<const Need> cost;
		Perks::Which          perk;
		const char*           does;       // on the line under the list
		const char*           doesShort;  // when that doesn't fit
	};
	inline constexpr std::array<Kind, kMods> kKinds{ {
		{ "None", BikeLook::kParts, {}, Perks::kPerks, "", "" },
		{ "Jet Injector", BikeLook::kFork, kJetInjectorCost, Perks::kScience2, "Uses one of your Jets when you take heavy damage", "Uses a Jet when you take heavy damage" },
		{ "Medic Pump", BikeLook::kFork, kMedicPumpCost, Perks::kScience4, "Uses a Stimpak when you are hit at low health", "Uses a Stimpak at low health" },
		{ "Explosive Shielding", BikeLook::kPanels, kExplosiveShieldingCost, Perks::kScience1, "Explosions do half the damage to the bike", "Half the damage by explosions" },
		{ "Muffled Exhaust", BikeLook::kEngine, kMuffledExhaustCost, Perks::kArmorer2, "Enemies hear the engine from half as far", "Heard from half as far" },
		{ "Calibrated Shocks", BikeLook::kFrame, kCalibratedShocksCost, Perks::kScience2, "The saddlebags hold 75 instead of 50", "Saddlebags hold 75" },
		{ "Kinetic Dynamo", BikeLook::kWheels, kKineticDynamoCost, Perks::kScience4, "Landing a jump puts a little charge into the core", "Landings charge the core a little" },
	} };

	using Fitted = std::array<std::uint8_t, BikeLook::kParts>;
	inline std::atomic<Fitted>        fitted{};    // what is in each part's slot
	inline std::atomic<std::uint32_t> owned{ 0 };  // the mods that are hers, a bit each (1 << number)

	// the mods for a part, in their order; the list shows None before them
	constexpr std::size_t CountFor(std::size_t a_part)
	{
		std::size_t n = 0;
		for (std::size_t i = 1; i < kMods; ++i) {
			n += kKinds[i].part == a_part;
		}
		return n;
	}
	constexpr std::uint8_t At(std::size_t a_part, std::size_t a_row)  // the mod on a line of its list
	{
		for (std::size_t i = 1; a_row > 0 && i < kMods; ++i) {
			if (kKinds[i].part == a_part && --a_row == 0) {
				return static_cast<std::uint8_t>(i);
			}
		}
		return kNone;
	}
	constexpr std::size_t RowOf(std::size_t a_part, std::uint8_t a_mod)
	{
		for (std::size_t row = 1; row <= CountFor(a_part); ++row) {
			if (At(a_part, row) == a_mod) {
				return row;
			}
		}
		return 0;
	}

	inline std::uint8_t On(std::size_t a_part) { return fitted.load()[a_part]; }
	inline bool         Hers(std::uint8_t a_mod) { return a_mod == kNone || (owned >> a_mod & 1u); }
	inline std::span<const Need> PriceOf(std::uint8_t a_mod) { return Hers(a_mod) || a_mod >= kMods ? std::span<const Need>{} : kKinds[a_mod].cost; }

	inline void Fit(std::size_t a_part, std::uint8_t a_mod)
	{
		auto now = fitted.load();
		now[a_part] = a_mod;
		fitted = now;
		owned |= a_mod != kNone ? 1u << a_mod : 0u;
	}

	// whether it is on the bike and does its work now
	inline bool Works(std::uint8_t a_mod)
	{
		const auto part = kKinds[a_mod].part;
		return On(part) == a_mod && !BikeWear::Broken(part);
	}

	// ------------------------------------------------------------------ what they do, in numbers (build 227)
	inline float BlastShare() { return Works(kExplosiveShielding) ? 0.5f : 1.0f; }     // of what an explosion does to the bike's parts
	inline float BagsHold() { return Works(kCalibratedShocks) ? 75.0f : 50.0f; }       // what the saddlebags hold (Saddlebags.h)

	// Kinetic Dynamo (Arli, 2026-12-28: "when your bike hits the ground after being airborne"): percent of a core a landing gives back, by how fast the bike came down, as
	// energy goes: 20 km/h, off something 1.6 m high: 1 %, about five seconds flat out; 30 km/h: 2.3 %; never more than 5 %. Little hops, under 0.6 m: nothing.
	inline float Landed(float a_speed)
	{
		const float kmh = a_speed * 3.6f;
		return kmh >= 12.0f ? std::min(0.0025f * kmh * kmh, 5.0f) : 0.0f;
	}
}
