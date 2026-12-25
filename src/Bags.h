#pragma once

#include "BikeLook.h"

// Build 185: the saddlebags as Arli chose them (2026-12-24): the Brotherhood scribe's satchel on both sides of the rear wheel. Three kinds, built and
// fitted in the Modify screen; a kind once built stays hers, so changing between them is free, also with things inside. Taking them off needs them empty.
// Build 186: they hang on two bolted steel clamps round the tail, with a rail on each side, instead of on leather straps over the rear fender (Arli: "it
// doesn't look believable because it's going too much against gravity").
// What they hold is Saddlebags.h's (build 184): the same storage whichever kind is on. They don't wear or break, and look the same clean or weathered.
// Their pieces in the bike's mesh are hidden while there are none (tools\nifsplit\add_bags.py; Driver.cpp, BikeMesh::Dress); pictures and materials
// by tools\saddlebags\pictures.py.
namespace Bags
{
	// saved by number (co-save record BAGS): only ever add at the end
	enum Kind : std::size_t { kNone, kCanvas, kBlack, kBlackBrown, kKinds };

	using BikeLook::Need;
	inline constexpr Need kCanvasCost[]{ { BikeLook::kLeather, 6 }, { BikeLook::kCloth, 6 }, { BikeLook::kSteel, 4 }, { BikeLook::kAdhesive, 2 } };
	inline constexpr Need kLeatherCost[]{ { BikeLook::kLeather, 12 }, { BikeLook::kSteel, 4 }, { BikeLook::kAdhesive, 2 } };

	struct Pair
	{
		const char*           name;
		const char*           body;    // material file of the bags themselves
		const char*           straps;  // and of their straps, buckles and handles, and the loops round the rails
		std::span<const Need> cost;    // to build them, both together
	};

	inline constexpr Pair kPairs[]{
		{ "None", nullptr, nullptr, {} },
		{ "Canvas", "Materials\\Roadworthy\\MC_Bags_Canvas.BGSM", "Materials\\Roadworthy\\MC_BagStraps_Brown.BGSM", kCanvasCost },
		{ "Black Leather", "Materials\\Roadworthy\\MC_Bags_Black.BGSM", "Materials\\Roadworthy\\MC_BagStraps_Black.BGSM", kLeatherCost },
		{ "Black Leather, Brown Straps", "Materials\\Roadworthy\\MC_Bags_Black.BGSM", "Materials\\Roadworthy\\MC_BagStraps_Brown.BGSM", kLeatherCost },
	};
	static_assert(std::size(kPairs) == kKinds);  // a kind's number is its line in the list

	// what holds them: bare steel, the same for every kind and whatever the frame wears (build 185 gave it the frame's finish; in black chrome it looked like leather)
	inline constexpr const char* kHolder = "Materials\\Roadworthy\\MC_BagSteel.BGSM";

	// The Modify screen runs on the game's helper threads, the bike's 3D is changed on the main thread.
	inline std::atomic<std::size_t>   fitted{ kNone };  // what is on the bike; this is what gets saved
	inline std::atomic<std::size_t>   shown{ kNone };   // what its 3D should wear: the same, or the kind being looked at in the Modify screen
	inline std::atomic<std::uint32_t> built{ 0 };       // the kinds that are hers, one bit each; saved

	// what fitting this kind costs now: nothing for none and for one that is hers
	inline std::span<const Need> PriceOf(std::size_t a_kind)
	{
		return a_kind >= kKinds || (built & (1u << a_kind)) || fitted == a_kind ? std::span<const Need>{} : kPairs[a_kind].cost;
	}

	// the whole list is hers: nothing in it costs anything any more
	inline bool AllBuilt()
	{
		for (std::size_t i = 0; i < kKinds; ++i) {
			if (!PriceOf(i).empty()) {
				return false;
			}
		}
		return true;
	}

	// Taking them off is refused while something is inside.
	inline bool CanFit(std::size_t a_kind, std::uint64_t a_things) { return a_kind < kKinds && (a_kind != kNone || fitted == kNone || a_things == 0); }

	// on the bike, and hers from now on
	inline void Fit(std::size_t a_kind)
	{
		if (a_kind != kNone) {
			built |= 1u << a_kind;
		}
		fitted = a_kind;
		shown = a_kind;
	}

	inline void Reset()
	{
		fitted = kNone;
		shown = kNone;
		built = 0;
	}

	// what is written to the co-save
	struct Saved
	{
		std::uint32_t built{ 0 };
		std::uint32_t fitted{ kNone };
	};
	static_assert(sizeof(Saved) == 8);

	inline Saved ToSave() { return { built, static_cast<std::uint32_t>(fitted.load()) }; }

	// A kind this build doesn't know (a save of a later one) is left off; the things in the bags stay where they are.
	inline void Restore(const Saved& a_saved)
	{
		built = a_saved.built & ((1u << kKinds) - 1) & ~1u;
		Fit(a_saved.fitted < kKinds ? a_saved.fitted : kNone);
	}
}
