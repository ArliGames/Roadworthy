#pragma once

// How much smoke a worn engine makes (build 73; steady since build 245). Only numbers here, tested by tools\simtest\smoke.cpp; Driver.cpp (UpdateSmoke)
// shows it with the add-on nodes of the mesh.
// Up to build 244 the effect was switched on for 0.2 to 0.5 s at a time, more often the worse the engine was, and looked like puffs. Arli, 2027-01-01: "a bit more
// flowing ... in a more steady fashion", and "I just was hoping for a steady amount". So it stays on, as the game does with it on broken robots, and how bad the engine is
// shows in the size of the smoke: a puff's size is the effect's own times its point's scale (found for the dust, build 203).

#include <algorithm>
#include <random>

namespace Smoke
{
	inline constexpr float kThin = 0.35f;          // the size right under 50 %, 1 = the effect as it is
	inline constexpr float kThickSeconds = 60.0f;  // full size, this long after the engine breaks
	inline constexpr float kSettleSeconds = 6.0f;  // the last of them: down to
	inline constexpr float kBroken = 0.6f;         // what goes on until it's repaired

	// a_worn: BikeWear::Worn, 0 at 50 % or better, 1 at 0 %. 0 = no smoke
	inline float Size(float a_worn, bool a_broken, float a_thickLeft)
	{
		if (a_broken) {
			return kBroken + (1.0f - kBroken) * std::clamp(a_thickLeft / kSettleSeconds, 0.0f, 1.0f);
		}
		return a_worn > 0.0f ? kThin + (1.0f - kThin) * std::min(a_worn, 1.0f) : 0.0f;
	}

	// a random number from 0 to 1, for whatever needs one
	inline float Draw()
	{
		static std::mt19937 dice{ std::random_device{}() };
		return std::uniform_real_distribution<float>{ 0.0f, 1.0f }(dice);
	}
}
