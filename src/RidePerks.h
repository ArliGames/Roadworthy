#pragma once

// Build 225: the perks for the distance ridden (Distance.h) in the Pip-Boy's list of perks (STAT, Perks), with the quest's biker as their picture. As with the
// bike's marker on the map (MapMarker.h): the game makes the movie's list again from nothing each time (PipboyPerksMenu::UpdateData, AE8430), and the plugin adds
// its lines at the end. They are no perks of the game's: one of those stays in a save as an empty entry for good once its mod is gone (986B40 reads it back so,
// and nothing takes it out). So nothing of them is in the game's part of a save, only in ours (co-save record DIST).
namespace RidePerks
{
	void Install();  // once, when the plugin loads
}
