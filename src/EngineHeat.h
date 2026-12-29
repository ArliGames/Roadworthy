#pragma once

// Build 232 (Arli: "Let's go ahead and add in the ticking after the engine is shut off"): the metal of a hot engine and its exhaust shrinks as it cools, and ticks.
// How hot the engine is and when a tick falls. Only numbers here, tested by tools\simtest\engineheat.cpp; Driver.cpp (UpdateTicking) plays them (record 847, Arli's
// recording cut into single ticks by tools\sound\ticks.py).
// It heats while it runs, the harder it works the hotter, and cools when it is off, fast at first. The ticks go with how hot it still is: many right after a long ride,
// then fewer and fewer over about three minutes, and none after a short one, which doesn't get it hot enough. They come unevenly, as each is a joint slipping by itself.
// Not saved: after a load the engine is cold.

#include <algorithm>
#include <cmath>

namespace EngineHeat
{
	inline constexpr float kIdling = 0.45f;       // how hot it gets just idling, of 1 = working flat out
	inline constexpr float kFullKmh = 90.0f;      // riding this fast is as much work as full throttle
	inline constexpr float kHeatSec = 80.0f;      // it is two thirds of the way there after this long
	inline constexpr float kCoolSec = 180.0f;     // and has lost two thirds of its heat after this long
	inline constexpr float kCoolWetSec = 12.0f;   // standing in water over the engine's bottom
	inline constexpr float kTicksFrom = 0.3f;     // cooler than this nothing ticks
	inline constexpr float kMost = 2.2f;          // ticks per second right after the hardest ride
	inline constexpr float kFewest = 0.03f;       // fewer than this per second: over
	inline constexpr float kQuietSec = 1.6f;      // from the engine going off to the first one that may come: it spins down first
	inline constexpr float kClosest = 0.07f;      // s between two
	inline constexpr float kSecPerHour = 180.0f;  // an hour of the game's that passed at once (waiting, sleeping, travelling) cools it as this many seconds: the game's own pace

	inline float Work(float a_throttle, float a_kmh) { return std::clamp(std::max(a_throttle, a_kmh / kFullKmh), 0.0f, 1.0f); }

	// ticks per second
	inline float Rate(float a_heat)
	{
		const float r = kMost * std::pow(std::clamp((a_heat - kTicksFrom) / (1.0f - kTicksFrom), 0.0f, 1.0f), 1.5f);
		return r < kFewest ? 0.0f : r;
	}

	struct Now
	{
		bool  runs{ false };
		float work{ 0.0f };         // Work()
		bool  inWater{ false };
		float hoursPassed{ 0.0f };  // of the game's, since the last frame
	};

	struct Engine
	{
		float heat{ 0.0f };   // 0 cold .. 1
		float off{ 0.0f };    // s since it went off
		float since{ 0.0f };  // s since the last tick
		float due{ 0.0f };    // ticks still to wait for the next one (runs down with Rate, so the gaps grow as it cools)

		// One frame. a_dice: a new number, evenly from 0 to below 1, each time it is called. True: a tick falls now.
		template <class Dice>
		bool Step(const Now& a_now, float a_dt, Dice&& a_dice)
		{
			if (a_now.runs) {
				heat += (kIdling + (1.0f - kIdling) * a_now.work - heat) * (1.0f - std::exp(-a_dt / kHeatSec));
				off = 0.0f;
				since = 0.0f;
				due = Gap(a_dice());
				return false;
			}
			const float passed = a_now.hoursPassed > 0.05f ? std::max(a_now.hoursPassed * kSecPerHour, a_dt) : a_dt;
			heat *= std::exp(-passed / (a_now.inWater ? kCoolWetSec : kCoolSec));
			off += a_dt;
			since += a_dt;
			if (a_now.inWater || off < kQuietSec) {
				return false;
			}
			due -= Rate(heat) * a_dt;
			if (due > 0.0f || since < kClosest || Rate(heat) <= 0.0f) {
				return false;
			}
			due = Gap(a_dice());
			since = 0.0f;
			return true;
		}

		bool Ticks() const { return Rate(heat) > 0.0f; }

		// how long until the next, in ticks: 1 on average, often much less, now and then three or four
		static float Gap(float a_dice) { return std::min(0.2f - 0.8f * std::log(1.0f - std::clamp(a_dice, 0.0f, 0.999f)), 4.0f); }
	};
}
