#pragma once

#include "RideCamera.h"

#include <cstdint>
#include <string>

// Build 60: the settings holotape (Arli's idea, agreed 2026-12-14). Roadworthy.esp has the holotape, its menu and two values that say
// which of the menu's lines are shown. No scripts: the game tells this plugin which line was picked. The values are constants to
// the game, so they never get into a save; the settings are kept in our own co-save, per save.
namespace Holotape
{
	// Crashes, landings and riding wear the parts down. Off: nothing is taken any more, what is worn stays worn until it's repaired.
	// Build 194, Arli: on Survival this is always on and the core use below always normal; the menu says so.
	bool Damage();

	// Build 137, Arli's idea ("a bit too shiny for the wasteland"): "Bike Look", clean or weathered, for every finish on the bike. Only the look:
	// Driver.cpp picks the material files by it (BikeMesh::FilesOf).
	bool Weathered();

	// Build 138: "Fusion Core Use", how fast riding drains a core: 1 (Normal), 0.5 (Low) or 0 (None). On top of what the engine itself uses
	// (BikeWear::CoreUse). A core has to be in either way. Build 207: normal is twice what it was (CoreDrain.h), so low is what normal was.
	float CoreUse();

	// Build 138: "Map Marker": the bike's icon on the Pip-Boy map. The game makes the map's list anew at every turn to another page or tab
	// (PipboyMenu::Call, AE4BD0, cases 3 and 4 through AE6A30), so it holds from the next look at the map.
	bool OnMap();

	// Build 155: "HUD Elements", a menu of its own: the core meter and the damage icon beside the compass while riding (Arli)
	bool CoreMeter();
	bool DamageIcon();

	// Build 173, Arli: "Companion Riding", on as it comes: whether a companion gets on behind her ([Ride] Passenger=0 in the ini takes the whole thing out)
	bool CompanionRides();

	// Since build 211 the next two are in a menu of their own, "Getting On and Off"
	// Build 179, Arli: "Mounting Animations", on as it comes: getting on seen as a movement (MountMove.h), and since build 181 getting off; off: at once, as up to build 178
	bool MountAnimations();
	// Build 180, Arli: "A single click button dismount option instead of the current hold"; holding as it comes (GetOffButton.h)
	bool GetsOffOnPress();
	// Build 189, Arli: "make the flame effect a toggle in the settings": "Exhaust Flame", on as it comes (Flame.h); off: no flame, no light, no sound
	bool ExhaustFlame();
	// Build 198, Arli: "you're right about the settings option toggle": "Controller Rumble", on as it comes (Rumble.h)
	// Build 199, Arli: "maybe we should have a Normal and Low setting in addition to off": how strong, 0 = off
	float ControllerRumble();
	// Build 210, a player's wish: "Engine Sound", Normal as it comes, or Loud, 4 dB more (Driver.cpp EngineAttenuation)
	bool LoudEngine();
	// Build 247, two players' wishes: "Riding Camera", for the view from outside: Free as it comes, Follow or Steer (RideCamera.h)
	RideCamera::Mode RidingCamera();

	std::string Described();  // all of them as they are now, for the log

	// "Emergency Recovery": build 133, Arli's rule: once every 24 hours of the game's time, and only outdoors (the bike would stand behind a
	// load door for that long). Days are the game's own count of the days passed.
	// Build 225: 12 with the perk "Roadside Assistance" (Distance.h, RecoveryHours). Build 246: off Survival 2, with the perk 1.
	int           HoursLeft(float a_days);               // until it can be done again; 0 = now
	void          Tell(float a_days, bool a_indoors);    // for its menu, which can be opened any time: twice a second
	bool          TakeRecovery();                        // "Bring the Motorcycle Here" was picked since the last call. The main thread does it once the menu is closed.
	void          Recovered(float a_days);               // it was done: the bike was brought to her
	float         SavedRecovery();                       // when it was last done, for the co-save; below 0 = not yet
	void          RestoreRecovery(float a_days);

	void Register();            // once all plugins are loaded
	void GiveOnce();            // getting on the bike (or as the quest's reward): she finds the holotape in her pockets, once; a new one she can make (build 194)
	std::uint32_t Saved();      // for the co-save
	void Restore(std::uint32_t a_saved);  // 0 = as it comes: damage on, a clean look, normal core use, on the map, not given yet
}
