#pragma once

// Build 73: how much smoke a worn engine makes (agreed with Arli). Only numbers here, tested by tools\simtest\smoke.cpp;
// Driver.cpp (UpdateSmoke) shows it with the add-on nodes of the mesh.
// Under 50 % the engine coughs short puffs, more and longer the worse it gets. For a minute after it breaks it smokes all
// the time, then a puff now and then until it's repaired.

#include <algorithm>
#include <random>

namespace Smoke
{
	inline constexpr float kThickSeconds = 60.0f;  // all the time, this long after the engine breaks
	inline constexpr float kWisp = 0.15f;          // after that: as much as an engine at about 42 %

	// a_worn: BikeWear::Worn, 0 at 50 % or better, 1 at 0 %. 0 = no smoke, 1 = all the time, between = puffs
	inline float Amount(float a_worn, bool a_broken, float a_thickLeft)
	{
		if (a_broken) {
			return a_thickLeft > 0.0f ? 1.0f : kWisp;
		}
		return std::clamp(a_worn, 0.0f, 1.0f);
	}

	inline float Share(float a_amount) { return 0.08f + 0.6f * a_amount; }       // part of the time it puffs
	inline float PuffSeconds(float a_amount) { return 0.2f + 0.3f * a_amount; }  // one puff, on average

	// switches between puffing and waiting; each stretch is drawn a bit longer or shorter, so it doesn't tick like a clock
	struct Puffer
	{
		bool  on{ false };
		float left{ 0.0f };  // seconds until it switches

		// a_draw: a random number from 0 to 1
		bool Step(float a_amount, float a_dt, float a_draw)
		{
			if (a_amount <= 0.0f || a_amount >= 1.0f) {
				on = a_amount > 0.0f;
				left = 0.0f;
				return on;
			}
			left -= a_dt;
			if (left <= 0.0f) {
				on = !on;
				const float puff = PuffSeconds(a_amount);
				const float share = Share(a_amount);
				left = on ? puff * (0.7f + 0.6f * a_draw) : puff * (1.0f - share) / share * (0.6f + 0.8f * a_draw);
			}
			return on;
		}
	};

	inline float Draw()
	{
		static std::mt19937 dice{ std::random_device{}() };
		return std::uniform_real_distribution<float>{ 0.0f, 1.0f }(dice);
	}
}
