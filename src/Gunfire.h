#pragma once

#include <cstdint>
#include <vector>

// Build 66: what hits the bike. The parked one: bullets, lasers, flames and explosions, whoever they come from. While she rides it
// the bike can't be hit itself (its collision is off then): every hit on her counts for it too. Agreed with Arli, 2026-12-13 and 14.
//
// The plugin looks on where the game works out what its projectiles and explosions have hit, and listens to the game's own news
// of hits for those on her. Nothing is changed there, nothing is added to the save. What a hit does is in BikeWear.h and Driver.cpp.
namespace Gunfire
{
	struct Hit
	{
		enum Kind : std::uint8_t { kShot, kExplosion, kOnHer, kExplosionOnHer };

		Kind          kind{ kShot };
		RE::NiPoint3  at;           // in the world; of an explosion its middle
		RE::NiPoint3  way;          // the way a bullet flew; (0, 0, 0) = not known
		float         damage{ 0 };  // the weapon's, with its mods, her perks, the distance and energy damage; before any armor
		std::uint32_t from{ 0 };    // the weapon or the explosion, for the log
	};

	// once, when the plugin loads
	void Install();

	// once the game's data is loaded
	void Listen();

	// Each frame, main thread. a_bike: the bike to look out for (empty: none); a_riding: she's on it
	void Watch(const RE::ObjectRefHandle& a_bike, bool a_riding);

	// what has hit it since the last time, main thread
	std::vector<Hit> Take();
}
