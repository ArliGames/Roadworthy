#pragma once

#include "Mods.h"

// Build 184: the saddlebags' storage. A container of our own (ESP record 835) stands in our hidden cell (its reference is 836, always there, never
// emptied by the game) and is opened from the bike with the game's own container menu, as the game does with its settlement traders' chests. What is
// in it is saved by the game like the contents of any container; nothing of it is in our co-save.
// The weight limit is the game's own for companions, answered for this container too: only as many as fit go in, the rest stays with her.
// Build 185: only with bags on the bike (Bags.h); how much is in them stands at the foot of their side of the transfer screen, as hers does on hers; and
// they open and close with the game's own duffle bag sounds.
namespace Saddlebags
{
	// what both together hold, in weight: 50 (Arli, 2026-12-25; 100 up to build 205), 75 with Calibrated Shocks (build 227); more than that stays in, nothing more fits
	inline float Holds() { return Mods::BagsHold(); }

	// at the plugin's start: the hooks for the weight limit
	void Install();

	// she looks at one of them, and the storage is there
	bool LookedAt(RE::TESObjectREFR* a_bike);

	// opens the container menu, heard from the bike; main thread
	void Open(RE::TESObjectREFR* a_bike);

	// what is in them
	struct Held
	{
		std::size_t   kinds{ 0 };
		std::uint64_t things{ 0 };
		float         weight{ 0.0f };
	};
	Held Look();

	// a weight as the game shows hers on the transfer screen (A56470): the whole number under it; and "37/50"
	constexpr int Shown(float a_weight) { return static_cast<int>(a_weight); }
	inline std::string OfAll(int a_shown) { return std::format("{}/{}", a_shown, Shown(Holds())); }

	// once the game's data is loaded: hears the container menu close, for the sound
	void Listen();

	// says in the log what is in them
	void Tell(const char* a_when);
}
