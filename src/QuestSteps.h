#pragma once

// Build 122. What the quest "Out on Bail" needs next, worked out from what is there now (the game itself saves where its things are and how far both quests are,
// so the plugin keeps nothing of its own in the save). No game code here: tools\simtest\quest.cpp tests it.
namespace QuestSteps
{
	struct Quest
	{
		bool started{ false };  // it runs, or it has run
		bool ready{ false };    // it runs and its things are found: objectives can be shown
		bool shown{ false };    // its objectives have been shown
		bool done{ false };     // completed
	};

	// What comes after the parts (build 129): the old motorcycle is repaired and the rideable one stands in its place, then a fusion core
	struct Repair
	{
		bool toHold{ false };     // as a part's: the quest doesn't hold the old motorcycle yet, which its marker points at
		bool partsLeft{ false };  // it is done, but she still has one of the parts
		bool shown{ false };      // "Repair the motorcycle" is shown
		bool done{ false };       // and completed
		bool oldStands{ false };  // the old motorcycle is still there
		bool inPlace{ false };    // the repair has just put the rideable one in its place
		bool drawn{ false };      // the rideable one can be seen
		bool coreShown{ false };  // "Insert a fusion core" is shown
		bool fueled{ false };     // there is a core in it
		bool locksmith{ false };  // she has what hotwiring takes (build 161)
	};

	// One of the three parts (build 127), each with its own objective of "Out on Bail".
	struct Part
	{
		bool toHold{ false };   // the quest doesn't hold it yet, and that wasn't tried since the save was loaded (a save whose quest began with an older build)
		bool toPutIn{ false };  // its toolbox or locker is here, it isn't in there, and that wasn't tried since the save was loaded
		bool withHer{ false };
		bool found{ false };    // its objective is completed
	};

	constexpr int kKeysPart = 1;  // of the three, the one she can do without

	struct Seen
	{
		bool  waiting{ false };   // the old motorcycle is still in the hidden cell: this save doesn't have the quest yet
		bool  toPlace{ false };   // something is to be put out that wasn't tried yet since the save was loaded (build 125: each thing by itself)
		bool  hasBike{ false };   // this save has a rideable motorcycle already
		bool  hasTape{ false };   // the mechanic's tape is with her
		bool  readTape{ false };  // she has opened an entry on it
		bool  inGarage{ false };  // she is in the station's garage
		Quest small;              // "Read the mechanic's holotape"
		Quest bail;               // "Out on Bail"
		Part  parts[3];
		Repair repair;
	};

	enum class Step
	{
		kNothing,
		kPutOut,      // the tape on the workbench, the old motorcycle by the cave, the markers at their places, the kit once "Out on Bail" runs
		kStartSmall,
		kShowSmall,
		kFinishSmall,
		kStartBail,
		kShowBail,
		kHoldParts,  // the quest is told which things the parts are: quest items from then on, she can't drop them
		kPutIn,      // a part into its toolbox or locker
		kFoundPart,
		kShowRepair,   // all three found (build 129)
		kRepaired,     // the parts used up; Driver.cpp has it done at once (Quest::Repaired), this is for a save made just before, or with a part left (build 129)
		kTakeOldAway,  // the old motorcycle, once the rideable one is seen in its place
		kShowCore,
		kFinishBail,
		kStop  // a completed quest that still runs: the game's own side quests stop themselves then, so nothing is held any more
	};

	// The garage of the Red Rocket Truck Stop, where the tape is (build 124): the room between its inner walls, in the building's own measures
	// (tools\quest\garage.py draws them from its mesh; references 001B5F12 and 000211C0, turned 225 degrees). a_*: where she stands in the Commonwealth.
	constexpr bool InGarage(float a_x, float a_y, float a_z)
	{
		constexpr float turned = -0.70710678f;  // both the cosine and the sine of 225 degrees
		const float     dx = a_x + 69232.0f, dy = a_y - 80304.0f, z = a_z - 7360.0f;
		const float     x = (dx - dy) * turned, y = (dx + dy) * turned;  // the game turns things clockwise, seen from above
		return x > 8.0f && x < 520.0f && y > 775.0f && y < 1400.0f && z > -30.0f && z < 200.0f;  // the big door is at x 523, the roof at z 320
	}

	// build 161: the two parts that nothing replaces, the cables and the kit
	constexpr bool FoundTheOthers(const Seen& a_seen)
	{
		for (int i = 0; i < 3; ++i) {
			if (i != kKeysPart && !a_seen.parts[i].found) {
				return false;
			}
		}
		return true;
	}

	// What the old motorcycle offers her. "Repair" with all three parts (build 129). "Hotwire" in place of the keys (build 161, Arli): with the other two, so
	// there's nothing to see before. Both are the same repair. Without Locksmith the prompt is there too (build 162, Arli): that's how they find out what it
	// takes; pressing it only tells them.
	enum class Prompt
	{
		kNone,
		kRepair,
		kHotwire,
		kNeedsPerk
	};

	constexpr Prompt PromptFor(const Seen& a_seen)
	{
		const auto& repair = a_seen.repair;
		const auto& keys = a_seen.parts[kKeysPart];
		if (!a_seen.bail.ready || !a_seen.bail.shown || a_seen.bail.done || repair.done || repair.inPlace || !repair.oldStands) {
			return Prompt::kNone;
		}
		if (repair.shown) {
			return Prompt::kRepair;
		}
		return !FoundTheOthers(a_seen) || keys.found || keys.withHer ? Prompt::kNone : repair.locksmith ? Prompt::kHotwire : Prompt::kNeedsPerk;
	}

	// the parts and the repair, while "Out on Bail" runs and its objectives are shown
	constexpr Step NextForBail(const Seen& a_seen)
	{
		const auto& repair = a_seen.repair;
		if (repair.oldStands && repair.drawn && (repair.inPlace || repair.done)) {
			return Step::kTakeOldAway;
		}
		if ((repair.shown || FoundTheOthers(a_seen)) && !repair.done && !repair.oldStands && !repair.inPlace) {
			return Step::kRepaired;  // saved between the two: the old motorcycle is gone, but the parts aren't used up (hotwired, its repair was never shown)
		}
		if (repair.done) {
			return !repair.coreShown ? Step::kShowCore : repair.fueled ? Step::kFinishBail : Step::kNothing;
		}
		for (const auto& part : a_seen.parts) {
			if (part.toHold) {
				return Step::kHoldParts;  // before any of them is put in or picked up
			}
		}
		if (repair.toHold) {
			return Step::kHoldParts;
		}
		for (const auto& part : a_seen.parts) {
			if (part.withHer && !part.found) {
				return Step::kFoundPart;
			}
		}
		for (const auto& part : a_seen.parts) {
			if (part.toPutIn && !part.withHer && !part.found) {
				return Step::kPutIn;  // never again once she has had it
			}
		}
		for (const auto& part : a_seen.parts) {
			if (!part.found) {
				return Step::kNothing;
			}
		}
		return repair.shown ? Step::kNothing : Step::kShowRepair;
	}

	constexpr Step Next(const Seen& a_seen)
	{
		if (a_seen.waiting && a_seen.hasBike) {
			return Step::kNothing;  // Arli, 2026-12-18: only in saves that don't have the motorcycle yet
		}
		if (a_seen.toPlace) {
			return Step::kPutOut;  // all of it the first time; later what a newer build added or placed elsewhere
		}
		if (a_seen.waiting) {
			return Step::kNothing;  // it was tried and didn't work: the log says why
		}
		if (a_seen.repair.done && a_seen.repair.partsLeft) {
			return Step::kRepaired;  // build 130, before the quest lets go of them
		}
		if ((a_seen.small.done && a_seen.small.ready) || (a_seen.bail.done && a_seen.bail.ready)) {
			return Step::kStop;
		}
		const bool read = a_seen.readTape || a_seen.small.done || a_seen.bail.started;  // the last two: read before this save was made
		if (read) {
			if (a_seen.small.ready && a_seen.small.shown && !a_seen.small.done) {
				return Step::kFinishSmall;
			}
			if (!a_seen.bail.started) {
				return Step::kStartBail;
			}
			if (!a_seen.bail.ready || a_seen.bail.done) {
				return Step::kNothing;
			}
			return a_seen.bail.shown ? NextForBail(a_seen) : Step::kShowBail;
		}
		if (!a_seen.small.started) {
			return a_seen.inGarage || a_seen.hasTape ? Step::kStartSmall : Step::kNothing;  // Arli, 2026-12-18: walking in starts it (build 124)
		}
		return a_seen.small.ready && !a_seen.small.shown ? Step::kShowSmall : Step::kNothing;
	}
}
