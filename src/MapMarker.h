#pragma once

// Build 110: the bike's marker on the Pip-Boy map, as the game shows where her last power armor is (Arli, 2026-12-16: "way C",
// step one). Each time the map page gets its data, the game makes the movie's list of markers again from nothing
// (PipboyMapMenu::UpdateData); the plugin adds one entry for the bike at its end, of the power armor's marker type (87), so the map
// treats it as the power armor's: it can be selected and shows its name, it is no fast travel destination. Nothing of the game's
// data is changed and nothing goes into a save: the list is the movie's, made again at every update.
//
// Build 111 (step two): Arli's own picture on that icon. The picture is a texture of the mod's own (Data\Textures\Roadworthy\
// MapMarker.dds, made by tools\mapmarker\make_marker_dds.py), handed to the game's image loader as the map's own picture is
// (img://RoadworthyMapMarker). Right after each of the two moments the map movie makes its icons (after the game's new data, and
// when the map picture has loaded), the bike's icon gets a Loader of that picture, and the power armor's drawing in it is hidden;
// the up/down arrows stay. The research is in PROGRESS.md ("The map icon, research", "Way C researched"). Build 113: both moments
// are heard on the Pip-Boy movie's stage, set up once per movie (build 111's hooks missed the switch between world and local).
namespace MapMarker
{
	// once, when the plugin loads. a_bike gives the bike (null: there is none, or it is disabled)
	void Install(RE::TESObjectREFR* (*a_bike)());

	// once the game's data is loaded (main thread): Arli's picture loaded and handed to the game's image loader
	void Ready();
}
