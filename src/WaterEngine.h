#pragma once

// Build 142: water in the engine (the water plan's step 3, PROGRESS.md 6b; Arli: "Break"). Only numbers here, tested by
// tools\simtest\waterengine.cpp; Driver.cpp (UpdateWaterEngine) does what comes of it.
// While it runs in water deeper than [Water] EngineFromM, water gets into the engine: the deeper, the faster. Its sound slows
// way down, the more is in it (build 144; the bike rides as with a dry engine, Arli), and it wears a little. Full, it breaks, however good it was before. Out of the water it dries again. So a crossing
// costs something and she makes it through; staying in kills the engine.

#include <algorithm>
#include <cmath>

namespace WaterEngine
{
	inline constexpr float kPerMetre = 0.35f;    // of it per second, for each metre over the harmless depth: full after 19 s at 0.5 m, 8 s at 0.7 m
	inline constexpr float kTopM = 0.93f;        // the engine's top above the ground: all of it under water, it gets no faster (5 s)
	inline constexpr float kDrySeconds = 10.0f;  // from full to dry, out of the water
	inline constexpr float kMostHarmless = 0.6f; // with damage switched off there is never more in it: it's heard, but doesn't break

	// a_time: [Water] EngineTime, how many times as long it takes; 0 = water never gets in
	inline float Filling(float a_depth, float a_from, float a_time)
	{
		return a_time <= 0.0f ? 0.0f : kPerMetre * std::max(std::min(a_depth, std::max(kTopM, a_from)) - a_from, 0.0f) / a_time;
	}

	// The pitch of its sound with water in it: from a_dry, what it would be without, down to a_lowest just before it breaks, whatever the
	// speed and the throttle. Sooner at first, so it's heard early that water is getting in.
	inline float Pitch(float a_water, float a_dry, float a_lowest) { return a_dry + (std::min(a_lowest, a_dry) - a_dry) * std::pow(std::clamp(a_water, 0.0f, 1.0f), 0.7f); }

	struct Engine
	{
		float water{ 0.0f };  // 0 dry .. 1 full

		bool Full() const { return water >= 1.0f; }

		// One frame. a_runs: the engine is on. a_harm: damage is switched on. a_share: how much a pre-war engine lets in of what an old one
		// does. Returns how much has got in (for the wear).
		float Step(float a_depth, float a_from, float a_time, bool a_runs, bool a_harm, float a_share, float a_dt)
		{
			const float was = water;
			if (const float in = Filling(a_depth, a_from, a_time); in <= 0.0f) {
				water = std::max(water - a_dt / kDrySeconds, 0.0f);
			} else if (a_runs) {  // switched off it stays as it is
				water = std::min(water + in * a_share * a_dt, a_harm ? 1.0f : std::max(kMostHarmless, water));
			}
			return std::max(water - was, 0.0f);
		}
	};
}
