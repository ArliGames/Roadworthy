#pragma once

#include <cstdint>
#include <string>

// Build 60: the settings holotape (Arli's idea, agreed 2026-12-14). Roadworthy.esp has the holotape, its menu and two values that say
// which of the menu's lines are shown. No scripts: the game tells this plugin which line was picked. The values are constants to
// the game, so they never get into a save; the settings are kept in our own co-save, per save.
namespace Holotape
{
	// Crashes, landings and riding wear the parts down. Off: nothing is taken any more, what is worn stays worn until it's repaired.
	bool Damage();

	// Build 137, Arli's idea ("a bit too shiny for the wasteland"): "Bike Look", clean or weathered, for every finish on the bike. Only the look:
	// Driver.cpp picks the material files by it (BikeMesh::FilesOf).
	bool Weathered();

	// Build 138: "Fusion Core Use", how fast riding drains a core: 1 (Normal), 0.5 (Low) or 0 (None). On top of what the engine itself uses
	// (BikeWear::CoreUse). A core has to be in either way.
	float CoreUse();

	// Build 138: "Map Marker": the bike's icon on the Pip-Boy map. The game makes the map's list anew at every turn to another page or tab
	// (PipboyMenu::Call, AE4BD0, cases 3 and 4 through AE6A30), so it holds from the next look at the map.
	bool OnMap();

	// Build 155: "HUD Elements", a menu of its own: the core meter and the damage icon beside the compass while riding (Arli)
	bool CoreMeter();
	bool DamageIcon();

	// Build 173, Arli: "Companion Riding", on as it comes: whether a companion gets on behind her ([Ride] Passenger=0 in the ini takes the whole thing out)
	bool CompanionRides();

	// Build 179, Arli: "Mounting Animations", on as it comes: getting on seen as a movement (MountMove.h), and since build 181 getting off; off: at once, as up to build 178
	bool MountAnimations();
	// Build 180, Arli: "A single click button dismount option instead of the current hold"; holding as it comes (GetOffButton.h)
	bool GetsOffOnPress();

	std::string Described();  // all of them as they are now, for the log

	// "Emergency Recovery": build 133, Arli's rule: once every 24 hours of the game's time, and only outdoors (the bike would stand behind a
	// load door for that long). Days are the game's own count of the days passed.
	constexpr int kRecoveryHours = 24;
	int           HoursLeft(float a_days);               // until it can be done again; 0 = now
	void          Tell(float a_days, bool a_indoors);    // for its menu, which can be opened any time: twice a second
	bool          TakeRecovery();                        // "Bring the Motorcycle Here" was picked since the last call. The main thread does it once the menu is closed.
	void          Recovered(float a_days);               // it was done: the bike was brought to her
	float         SavedRecovery();                       // when it was last done, for the co-save; below 0 = not yet
	void          RestoreRecovery(float a_days);

	void Register();            // once all plugins are loaded
	void GiveIfMissing();       // getting on the bike (or as the quest's reward): she finds the holotape in her pockets if she hasn't got it; build 169: also one she lost
	bool Keeps(const void* a_thing, std::uint32_t a_count);  // build 170: is this her only settings tape? Then it can't be dropped, stored or sold (Driver.cpp, InstallKeepTapeHooks)
	std::uint32_t Saved();      // for the co-save
	void Restore(std::uint32_t a_saved);  // 0 = as it comes: damage on, a clean look, normal core use, on the map, not given yet
}
