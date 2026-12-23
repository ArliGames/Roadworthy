#pragma once

#include <cstdint>

// Build 122: the quest "Out on Bail" (Arli's design, agreed 2026-12-18), step one: the mechanic's tape in the Red Rocket garage, the old motorcycle by the cave,
// both quests and the markers. The records are Roadworthy.esp's (tools\esp\make_esp.py); no scripts. The things wait in a hidden cell of our own and are moved to
// their places once, in a save without the motorcycle. What comes next is worked out in QuestSteps.h.
// Build 127, step two: the three parts. The kit lies on the trailer's crate; the cables and the keys are put into the cave's toolbox and the jail room's locker when
// she comes into those places. All three are quest items.
// Build 129, step three: with all three the old motorcycle has a prompt, "Repair"; Driver.cpp does the repair and puts the rideable one in its place. A fusion
// core in it completes the quest, and she gets the settings tape. Until the repair no motorcycle is made (the recovery says so).
// Build 161: without the keys, but with the cables, the kit and the first rank of Locksmith, its prompt is "Hotwire (Locksmith 1)": the same repair.
// Build 162: without the perk the prompt is there too; pressing it brings a message, and she says what she says at a lock that is too hard for her.
namespace Quest
{
	// what Driver.cpp knows about the rideable motorcycle
	struct Bike
	{
		bool there{ false };    // this save has one, wherever it is
		bool drawn{ false };    // it can be seen
		bool fueled{ false };   // it has a fusion core
		bool inPlace{ false };  // the repair has just put it where the old one stands
	};

	void Install();                                                      // as the plugin is loaded (build 161)
	void Register();                                                     // once all plugins are loaded
	void Tick(const Bike& a_bike);                                       // twice a second while the game runs (not in the Pip-Boy or other pausing menus)
	void TerminalLine(std::uint32_t a_terminal, std::uint16_t a_line);  // a line of any terminal or holotape was opened
	void Forget();                                                       // another game is loading or starting

	// build 129
	RE::TESObjectREFR* ToRepair();  // the old motorcycle while she can repair it, else nothing
	void               Pressed(const RE::TESObjectREFR* a_ref);  // she activated something else: tells her what hotwiring takes, if it's the old motorcycle (build 162)
	void               Repaired();  // it is, and she is done at it: the parts are used up, its objective is completed
	bool               Earned();    // she may have the motorcycle: it's repaired (or there is no quest, with an older Roadworthy.esp)
	bool               GivesTape(); // the settings tape will be the quest's reward
}
