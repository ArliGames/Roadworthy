#pragma once

#include <cstdint>

// Pieces fly off a part when it breaks (build 71; agreed with Arli 2026-12-14): bits of its panels, torn off where they were, and a few
// bolts and links for the engine, frame, fork and wheels. Each is a BSTempEffectDebris, what the game makes of a spent shell casing
// and of the bits of an object that breaks: no reference, nothing of it is kept, the game takes it away when its time is up or the
// place is left. They fall on the ground, walls and big things only, not on people or the riding bike. Main thread only.
namespace Pieces
{
	// every frame: reads the models ahead, one a frame, while a part may break (a_wanted), and lets go of them when none may
	void KeepReady(bool a_wanted);

	// lets go of a model of the game's (build 218: also for the first-person handlebar), with the game's own code
	void LetGoOf(RE::BSModelDB::Handle& a_held);

	// a_parts: one bit per part (BikeLook). a_speed: the bike's, game units a second
	void Throw(std::uint32_t a_parts, RE::NiAVObject* a_bike, RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_speed);
}
