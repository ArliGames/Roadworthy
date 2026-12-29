#pragma once

#include <cstdint>

// Build 65: the bullet holes on the bike go when the part they are on is repaired, or another one is put on (Arli, 2026-12-14).
// The holes are the game's own. It keeps those of the whole world in one list (uMaxDecals of them, the oldest goes first), saves
// them, and drops the ones of an area when that area unloads. A hole is taken off that list here the way the game does it then.
namespace BulletHoles
{
	// Main thread only. a_bike: the bike's 3D; a_parts: one bit per BikeLook::Part
	// build 224: a_parts 0 = only those on a fender that has come off
	void Remove(const RE::NiAVObject* a_bike, std::uint32_t a_parts);
}
