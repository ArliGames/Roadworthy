#pragma once

#include <cstdint>
#include <cstring>

namespace Hooks
{
	// a 5-byte call at a_site to a_target, as in the game's own code; anything else (another mod's change) is left alone
	inline bool CallsTo(std::uintptr_t a_site, std::uintptr_t a_target)
	{
		const auto p = reinterpret_cast<const std::uint8_t*>(a_site);
		if (p[0] != 0xE8) {
			return false;
		}
		std::int32_t rel;
		std::memcpy(&rel, p + 1, sizeof(rel));
		return a_site + 5 + static_cast<std::intptr_t>(rel) == a_target;
	}
}
