#pragma once

#include "Platform.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace Hooks
{
	// build 218: the game from before its update of 2024 (1.10.163, "old-gen"). The numbers of its functions come from the library's table (REL/OldIDs.h,
	// made by tools\re\old\make_table.py); where a place inside a function or the way something is done differs, the code asks here.
	inline bool OldGame()
	{
		static const bool old = REX::FModule::GetExecutingModule().GetFileVersion() == REL::Version{ 1, 10, 163, 0 };
		return old;
	}

	// a place inside a function of the game: so many bytes from its start in the current game, so many in 1.10.163 (tools\re\old\hooks.py)
	inline std::uintptr_t Place(std::uint64_t a_function, std::uintptr_t a_now, std::uintptr_t a_then)
	{
		return REL::ID(a_function).address() + (OldGame() ? a_then : a_now);
	}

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

	// build 248: where a 5-byte call at a_site goes now if another mod has put its own in there: a place outside the game's program. 0 = the site is as the
	// game has it, or changed in some other way, which is left alone. Calling on to it (what write_call returns) keeps the other mod's part working.
	inline std::uintptr_t CallOfAnotherMod(std::uintptr_t a_site)
	{
		const auto p = reinterpret_cast<const std::uint8_t*>(a_site);
		if (p[0] != 0xE8) {
			return 0;
		}
		std::int32_t rel;
		std::memcpy(&rel, p + 1, sizeof(rel));
		const auto to = a_site + 5 + static_cast<std::intptr_t>(rel);
		return Platform::ModuleAt(to) == Platform::ModuleAt(a_site) ? 0 : to;
	}

	// whose it is, for the log: the file the place is in, or the one a jump there leads to (mods put "jmp [next 8 bytes]" near the game's program)
	inline std::string ModNameAt(std::uintptr_t a_place)
	{
		void* mod = Platform::ModuleAt(a_place);
		if (const auto p = reinterpret_cast<const std::uint8_t*>(a_place); !mod && p[0] == 0xFF && p[1] == 0x25) {
			std::int32_t rel;
			std::memcpy(&rel, p + 2, sizeof(rel));
			if (rel == 0) {
				std::uintptr_t to;
				std::memcpy(&to, p + 6, sizeof(to));
				mod = Platform::ModuleAt(to);
			}
		}
		const auto name = Platform::FileNameOf(mod);
		return name.empty() ? "another mod" : name;
	}
}
