#pragma once

#include "Perks.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

// Build 224: the bike's fenders can come off (a player's wish; Arli, 2026-12-28: a line of the Modify screen that asks for Scrapper). Only looks:
// nothing else changes. The rear one takes the tail light along, the front one its little lamp; they are gone for shots, bullet holes and what flies off too.
// Their pieces of the mesh: tools\nifsplit\add_fenders.py. Putting one back asks for nothing.
namespace Fenders
{
	// saved by number (co-save record FEND): only ever add at the end
	enum Kind : std::uint32_t { kBoth, kFrontOnly, kNone, kBackOnly, kKinds };  // kBackOnly: build 228 (Arli: "it's probably more likely than the front anyway")
	enum Which : std::size_t { kRear, kFront };  // as in BikeSurfaces.inc
	inline constexpr const char* kNames[kKinds]{ "Both", "Front Only", "None", "Back Only" };

	constexpr bool On(std::uint32_t a_kind, std::size_t a_which) { return a_kind == kBoth || a_kind == (a_which == kRear ? kBackOnly : kFrontOnly); }

	// the Modify screen's lines, in this order (build 228; up to 227 a line's number was the choice's)
	inline constexpr std::uint32_t kLines[kKinds]{ kBoth, kBackOnly, kFrontOnly, kNone };
	constexpr std::uint32_t        At(int a_line) { return a_line >= 0 && a_line < static_cast<int>(kKinds) ? kLines[a_line] : static_cast<std::uint32_t>(kBoth); }
	constexpr int                  LineOf(std::uint32_t a_kind)
	{
		for (int i = 0; i < static_cast<int>(kKinds); ++i) {
			if (kLines[i] == a_kind) {
				return i;
			}
		}
		return 0;
	}

	// The Modify screen runs on the game's helper threads, the bike's 3D is changed on the main thread.
	inline std::atomic<std::uint32_t> fitted{ kBoth };  // what is on the bike; saved
	inline std::atomic<std::uint32_t> shown{ kBoth };   // the same, or the choice being looked at in the Modify screen
	inline std::atomic<bool>          loose{ false };   // one came off: its bullet holes hang in the air until the main thread takes them away

	inline constexpr Perks::Which kPerk = Perks::kScrapper1;

	// whether this choice takes a fender off that is on
	inline bool TakesOff(std::uint32_t a_kind)
	{
		const auto now = fitted.load();
		return (On(now, kRear) && !On(a_kind, kRear)) || (On(now, kFront) && !On(a_kind, kFront));
	}
	inline bool CanFit(std::uint32_t a_kind) { return a_kind < kKinds && (!TakesOff(a_kind) || Perks::Has(kPerk)); }

	inline void Fit(std::uint32_t a_kind)
	{
		loose = loose || TakesOff(a_kind);
		fitted = a_kind;
		shown = a_kind;
	}
	inline void Restore(std::uint32_t a_saved)  // a choice this build doesn't know: both
	{
		fitted = a_saved < kKinds ? a_saved : static_cast<std::uint32_t>(kBoth);
		shown = fitted.load();
		loose = false;
	}
}
