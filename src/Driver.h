#pragma once

namespace Driver
{
	// installs the PlayerCharacter::Update vfunc hook and the co-save callbacks; call from F4SEPlugin_Load
	void Install();

	// F4SE message hooks
	void OnPreLoadGame();
	void OnDataReady();  // registers for activation (looking at the bike and pressing Activate gets on)
	void OnPostLoadGame();
	void OnNewGame();
	void OnPreSaveGame();

	// the bike, or null when there is none or it is disabled (build 110: for MapMarker)
	RE::TESObjectREFR* Bike();
}
