#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

// Build 222: the game's perks that something on the bike asks for, as the power armor station's recipes do (Arli, 2026-12-28: "follow suit with the power
// armor progression"). The Modify screen looks them up on the main thread and asks here; nothing is given, taken or saved.
namespace Perks
{
	enum Which : std::uint8_t { kScience1, kScience2, kScience4, kArmorer1, kArmorer2, kArmorer3, kScrapper1, kPerks };

	struct Perk
	{
		std::uint32_t form;  // in Fallout4.esm; each rank is a perk of its own, and she keeps the lower ones
		int           rank;  // as shown behind its name
		const char*   name;  // only if the game's isn't there
	};
	inline constexpr std::array<Perk, kPerks> kAll{ {
		{ 0x000264D9, 1, "Science!" },
		{ 0x000264DA, 2, "Science!" },
		{ 0x0016578F, 4, "Science!" },
		{ 0x0004B254, 1, "Armorer" },
		{ 0x0004B255, 2, "Armorer" },
		{ 0x0004B256, 3, "Armorer" },
		{ 0x00065E65, 1, "Scrapper" },
	} };

	inline std::atomic<std::uint32_t> has{ 0 };  // a bit each
	inline bool                       Has(Which a_perk) { return has & (1u << a_perk); }
}
