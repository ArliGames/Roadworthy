#pragma once

#include "BikeLook.h"

#include <cstdint>
#include <string>
#include <string_view>

// Build 214 (Arli's idea): picking up an issue of Hot Rodder, the game opens it in its item viewer and says "Permanently unlock a new custom paint job for
// your Power Armor."; build 215 ends that sentence "and Motorcycle." (Arli: "Leaves it so that you have to go see what you unlocked"). The game asks for the
// message's text as the viewer opens (A614D0, ID 2223020), and only that answer is changed: the message's record stays as it is, nothing goes into a save.
// A text that doesn't end like that (another language's, another mod's) stays as it is and gets build 214's line under it, with the paints' names.
namespace HotRodder
{
	inline constexpr std::string_view kGameEnds = "Power Armor.", kOursEnds = "Power Armor and Motorcycle.";

	// the line for an issue (BikeLook::kIssues), with the paints as the Modify screen calls them and in its order
	inline std::string LineFor(std::size_t a_issue)
	{
		std::string names;
		int         count = 0;
		for (const auto f : BikeLook::kPanelsOffered) {
			if (BikeLook::IssueFor(BikeLook::kPanels, f) == static_cast<int>(a_issue)) {
				names += std::string(count++ ? " and " : "") + BikeLook::kPanelFinishes[f].name;
			}
		}
		return count ? "Permanently unlock the " + names + (count > 1 ? " paint jobs" : " paint job") + " for your motorcycle." : "";
	}

	// the viewer's text for a message: the game's, and for one of the three issues' the motorcycle in it; a text that isn't there stays so
	inline std::string TextFor(std::uint32_t a_message, std::string a_text)
	{
		for (std::size_t i = 0; i < std::size(BikeLook::kIssues); ++i) {
			if (BikeLook::kIssues[i].message == a_message && !a_text.empty()) {
				if (a_text.ends_with(kGameEnds)) {
					return a_text.replace(a_text.size() - kGameEnds.size(), kGameEnds.size(), kOursEnds);
				}
				return a_text + "\r\n" + LineFor(i);
			}
		}
		return a_text;
	}

	void Install();
}
