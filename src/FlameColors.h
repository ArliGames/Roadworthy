#pragma once

#include "BikeLook.h"
#include "Flame.h"

// Build 192: the flame's colours (agreed with Arli, 2026-12-24): a line in the Modify screen under the headlight's. Blue is on the bike from the start;
// each of the others is paid for once, with what colours a flame for real where the game has it (copper green, fertilizer, which is saltpetre, violet,
// strontium red, and that is in fallout), and is hers from then on, so changing between them is free, as the headlight's types and the saddlebags' kinds.
// Every colour turns orange at its tip, where it burns out, as a jet's does; Traditional is the flame of a wood fire on a small blue root. Each has ten
// pieces of its own in the bike's mesh and a picture of its own (tools\flame\add_flame.py, COLOURS); Driver.cpp, UpdateFlame, shows the fitted one's.
// Build 193 (Arli: "we should probably have the flame preview of some kind, along with the sound effect"): while the list of colours is open the one she is on
// burns at the bike with its sounds (Burner::Look), one she can't pay for too, whatever the tape's switch says.
namespace Flame
{
	// saved by number (co-save record FLAM): only ever add at the end
	enum Color : std::size_t { kBlue, kGreen, kViolet, kRed, kTraditional, kColors };

	using BikeLook::Need;
	inline constexpr Need kGreenCost[]{ { BikeLook::kCopper, 3 } };
	inline constexpr Need kVioletCost[]{ { BikeLook::kFertilizer, 3 } };
	inline constexpr Need kRedCost[]{ { BikeLook::kNuclear, 1 } };
	inline constexpr Need kTraditionalCost[]{ { BikeLook::kOil, 3 } };

	struct Kind
	{
		const char*           name;         // in the list, and in its pieces' names
		float                 light[2][3];  // the light it gives, and that of a pop going out
		std::span<const Need> cost;         // to have it
	};

	inline constexpr Kind kKinds[]{
		{ "Blue", { { 0.12f, 0.35f, 1.0f }, { 1.0f, 0.38f, 0.10f } }, {} },
		{ "Green", { { 0.10f, 1.0f, 0.22f }, { 1.0f, 0.48f, 0.08f } }, kGreenCost },
		{ "Violet", { { 0.42f, 0.14f, 1.0f }, { 1.0f, 0.34f, 0.16f } }, kVioletCost },
		{ "Red", { { 1.0f, 0.10f, 0.07f }, { 1.0f, 0.40f, 0.07f } }, kRedCost },
		{ "Traditional", { { 1.0f, 0.45f, 0.12f }, { 1.0f, 0.22f, 0.04f } }, kTraditionalCost },
	};
	static_assert(std::size(kKinds) == kColors);  // a colour's number is its line in the list

	inline std::string PieceName(std::size_t a_color, int a_shape) { return std::string("MC_Flame") + kKinds[a_color].name + "_" + kPieces[a_shape]; }

	// The Modify screen runs on the game's helper threads, the flame is shown on the main thread.
	inline std::atomic<std::size_t>   fitted{ kBlue };       // saved
	inline std::atomic<std::uint32_t> built{ 1u << kBlue };  // the colours that are hers, one bit each; saved

	// what fitting this one costs now: nothing for one that is hers
	inline std::span<const Need> PriceOf(std::size_t a_color)
	{
		return a_color >= kColors || (built & (1u << a_color)) || fitted == a_color ? std::span<const Need>{} : kKinds[a_color].cost;
	}

	// the whole list is hers: nothing in it costs anything any more
	inline bool AllBuilt()
	{
		for (std::size_t i = 0; i < kColors; ++i) {
			if (!PriceOf(i).empty()) {
				return false;
			}
		}
		return true;
	}

	// burns from now on, and is hers
	inline void Fit(std::size_t a_color)
	{
		built |= 1u << a_color;
		fitted = a_color;
	}

	inline void Reset()
	{
		fitted = kBlue;
		built = 1u << kBlue;
	}

	// what is written to the co-save
	struct Saved
	{
		std::uint32_t built{ 1u << kBlue };
		std::uint32_t fitted{ kBlue };
	};
	static_assert(sizeof(Saved) == 8);

	inline Saved ToSave() { return { built, static_cast<std::uint32_t>(fitted.load()) }; }

	// a colour this build doesn't know (a save of a later one): blue
	inline void Restore(const Saved& a_saved)
	{
		built = (a_saved.built & ((1u << kColors) - 1)) | 1u << kBlue;
		Fit(a_saved.fitted < kColors ? a_saved.fitted : kBlue);
	}
}
