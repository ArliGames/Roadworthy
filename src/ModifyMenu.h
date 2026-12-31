#pragma once

#include "BikeLook.h"

// Build 44: "X Modify" beside "A Ride" on the bike, and the Modify screen it opens.
// Build 47: the screen changes the bike. A part, then what it can have on it; the bike shows each choice at once, A fits it,
// B puts back what was there. What is fitted is in BikeLook.h: Driver.cpp puts it on the bike and saves it.
// Build 48: pre-war parts and paint cost components from the junk she carries, shown and taken like at the game's workbenches.
// Build 49: the list stands at the left edge. She kneels at the bike first (Driver.cpp) and gets up afterwards: the screen is
// open all that time, which is what keeps the game from saving halfway, but its list is only shown while she's down.
// Build 52: the fusion core's line opens a list too: none, the one in the bike, and those she carries by their charge.
// Build 55: the list of parts shows how worn each one is (BikeWear.h), and X repairs the chosen one for components.
// Build 56: it sounds like the game's workbenches: moving, choosing, going back, and the work itself when something is built or repaired.
// Build 76: a line for the headlight (Headlight.h): its types are built and fitted like the finishes of a part. With eight lines the list of
// parts scrolls like the others.
//
// Build 222 (Arli, with pictures of the power armor station): a part that wears opens its mod slots first, Model (how strong it is, BikeLook::Model) and Finish
// (how it looks), and each of those its list. Models ask for the power armor's perks (Perks.h).
//
// Build 185: a line for the saddlebags (Bags.h), with what is in them and what they hold: none, canvas, or two of black leather. They come off only empty.
//
// The button: the game keeps a list of helpers it asks what can be done with the object being looked at (its own
// perks and companions use it). The plugin adds one helper of its own to that list, in memory only: no perk, no
// record, nothing in the save.
// The screen: a menu of our own, registered with the game's menu system the way its own menus are, from the small
// file Interface\RoadworthyModifyMenu.swf (tools\menu\make_swf.py). Everything in it is drawn by ModifyMenu.cpp.

namespace ModifyMenu
{
	// the list of parts: BikeLook's parts, then these four lines
	inline constexpr int kHeadlightLine = static_cast<int>(BikeLook::kParts), kFlameLine = kHeadlightLine + 1, kBagsLine = kFlameLine + 1, kFendersLine = kBagsLine + 1, kCoreLine = kFendersLine + 1;

	// a core's charge as the screen says it: the whole percents the Pip-Boy shows, but never 0 for one that still runs
	inline int ShownCharge(float a_percent) { return std::max(static_cast<int>(a_percent), 1); }

	// fusion cores she carries that show the same charge
	struct CarriedCores
	{
		int  charge{ 0 };
		int  count{ 0 };
		bool operator==(const CarriedCores&) const = default;
	};

	// what Driver.cpp does for the fusion core's list; called from Update
	struct CoreWork
	{
		// those she carries, the fullest first
		std::vector<CarriedCores> (*carried)();

		// Puts a carried core that shows this charge in the bike (0: none); the one that was in it goes back to her with the charge it
		// has left. Returns what the bike has then, as Update is told it; nothing if it couldn't be done.
		std::optional<float> (*change)(int a_charge);
	};

	// once the game's data is loaded: tells the menu system about the screen
	void Register(const CoreWork& a_cores);

	// each frame: which bike can be modified (an empty handle: none right now) and the charge of its fusion core in percent
	// (negative: none in it). Closes the screen when there is no bike. Returns true while the screen is open.
	bool Update(const RE::ObjectRefHandle& a_bike, float a_core);

	// she's down (or can't kneel here): the list may be seen
	void ShowList();

	// Build 129: the screen without its list, for the quest's repair: she kneels at the old motorcycle as for Modify, nothing can be saved halfway, and
	// B or Esc stops it. False: it can't be shown.
	bool OpenForWork();

	// the station's sounds for these components, while the screen is open
	void PlayWork(std::span<const BikeLook::Need> a_parts);

	// the line of the list of parts the player is on: a BikeLook::Part, kHeadlightLine, kFlameLine, kBagsLine or kCoreLine; build 222: also while that part's
	// slots or models are listed; -1 = none of these lists is open
	int LookedAt();

	// build 193: the flame's colour (Flame::Color) the player is on in the list of colours; -1 = that list isn't open
	int FlameLookedAt();

	// build 243: the mouse's pointer is on the list (no controller in use)
	bool PointerShown();

	// the player has closed the list; the screen itself stays until Close
	bool Leaving();

	void Close(const char* a_why);
}
