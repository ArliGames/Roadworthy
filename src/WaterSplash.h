#pragma once

// Build 140: what the wheels do to the water (PROGRESS.md section 6, 6b, step 2; agreed with Arli). Only numbers here, tested by
// tools\simtest\splash.cpp; Driver.cpp (UpdateSplashes) shows and plays it with the game's own splashes, ripples and sounds.
// Slow: the small splash of wading feet at each wheel. Faster: the spray of something hitting the water, bigger and closer together
// the faster she rides. Riding in fast, or landing in water: one splash of the game's for a thing falling in, with its own sound.
// Build 141: the steady sound of riding through it.

#include <algorithm>
#include <cmath>

namespace WaterSplash
{
	inline constexpr float kWet = 0.03f;         // m: a wheel this deep is in the water
	inline constexpr float kUnder = 1.5f;        // m: from here on the whole bike is under, nothing of it touches the surface
	inline constexpr float kWadeKmh = 2.0f;      // slower than this the water is left alone
	inline constexpr float kSprayKmh = 14.0f;    // from here on the wheels throw up spray
	inline constexpr float kFullKmh = 50.0f;     // ... all of it
	inline constexpr float kEntryKmh = 12.0f;    // riding in (or landing) faster than this is heard
	inline constexpr float kEntryAgain = 0.8f;   // s: the shortest time between two of those
	inline constexpr float kDryBefore = 0.3f;    // s out of the water before riding in counts again (a bump at its edge isn't riding in)

	struct Wheel
	{
		float depth{ -1.0f };  // m, from the wheel's bottom to the surface; <= 0 = out of the water
		float ms{ 0.0f };      // how fast it goes through the water, m/s (the rear one: or spins in it)
	};

	enum Kind
	{
		kNone,
		kWade,   // the splash of wading feet
		kSpray,  // the spray of something hitting the water
	};
	struct Splash
	{
		Kind  kind{ kNone };
		float scale{ 0.0f };
	};

	// 0 at kSprayKmh .. 1 at kFullKmh
	inline float Hard(float a_ms) { return std::clamp((a_ms * 3.6f - kSprayKmh) / (kFullKmh - kSprayKmh), 0.0f, 1.0f); }

	// how big one splash of a wheel is: by its speed, less in a film of water and less again once it runs deep under the surface
	inline Splash Of(const Wheel& a_wheel)
	{
		const float kmh = a_wheel.ms * 3.6f;
		if (a_wheel.depth < kWet || a_wheel.depth > kUnder || kmh < kWadeKmh) {
			return {};
		}
		if (kmh < kSprayKmh) {
			return { kWade, 0.8f + 0.5f * kmh / kSprayKmh };
		}
		const float film = std::clamp(a_wheel.depth / 0.12f, 0.45f, 1.0f);
		const float under = std::clamp(1.0f - (a_wheel.depth - 0.35f) / 0.7f, 0.5f, 1.0f);
		return { kSpray, (0.3f + 0.6f * Hard(a_wheel.ms)) * film * under };
	}

	// seconds until that wheel's next one: wading a steady swash, then one about every 0.9 m, at most seven a second
	inline float Every(const Wheel& a_wheel)
	{
		return a_wheel.ms * 3.6f < kSprayKmh ? 0.20f : std::clamp(0.9f / a_wheel.ms, 0.14f, 0.23f);
	}

	// Build 141: the sound of riding through it, two steady recordings of the game's at once (Arli's pick of four samples, "Stream then churn"):
	// the river's stream when slow, turning into the water churning under a waterfall with the speed. Build 140 played wading steps, one
	// after the other, which repeated noticeably. How far each is below its own loudness (hundredths of a dB) and how fast both play.
	inline constexpr int kSilent = 10000;
	struct Bed
	{
		int   stream{ kSilent };
		int   churn{ kSilent };
		float rate{ 1.0f };
	};
	// a_there: 0..1, how much of it there is (it comes and goes over a moment at the water's edge)
	inline Bed BedAt(float a_ms, float a_there)
	{
		// How loud the two recordings are, measured (dB(A)). The stream is a stereo file, -21.8 as the middle of its two sides; the game
		// gives its 3D mixer every channel at full strength (164E040, 164E490), so it comes out 6 dB louder.
		constexpr float kStreamDb = -21.8f + 6.0f, kChurnDb = -16.9f;
		const float kmh = a_ms * 3.6f;
		const float k = std::clamp((kmh - 1.0f) / 49.0f, 0.0f, 1.0f);
		const float loud = -36.0f + 13.0f * std::sqrt(k);  // together, dB(A): a little over the engine at every speed
		const float churn = 0.75f * std::clamp((kmh - 10.0f) / 25.0f, 0.0f, 1.0f);  // its share of that
		const float moving = std::clamp(kmh / 4.0f, 0.0f, 1.0f) * std::clamp(a_there, 0.0f, 1.0f);
		const auto  down = [&](float a_own, float a_share) {
			const float part = moving * std::sqrt(a_share);
			return part < 0.003f ? kSilent : std::clamp(static_cast<int>(100.0f * (a_own - loud - 20.0f * std::log10(part))), 0, kSilent);
		};
		return { down(kStreamDb, 1.0f - churn), down(kChurnDb, churn), 0.85f + 0.30f * k };
	}

	// the speed and the edge of the water as they are heard: both follow over a moment
	struct Hearing
	{
		float ms{ 0.0f };
		float there{ 0.0f };

		Bed Step(const Wheel (&a_wheels)[2], float a_dt)
		{
			float fastest = 0.0f;
			bool  in = false;
			for (const auto& w : a_wheels) {
				if (w.depth >= kWet && w.depth <= kUnder) {
					in = true;
					fastest = std::max(fastest, w.ms);
				}
			}
			if (in) {
				ms += (fastest - ms) * (1.0f - std::exp(-5.0f * a_dt));  // out of it, it dies away as it was
			}
			there = std::clamp(there + (in ? a_dt / 0.15f : -a_dt / 0.5f), 0.0f, 1.0f);
			if (there <= 0.0f) {
				ms = 0.0f;
			}
			return BedAt(ms, there);
		}
	};

	// How heavy a thing the game should take the bike for as it rides or falls in: over 5 its small splash, over 25 the middle one, over 50
	// the large one (fSplashSoundLight, Medium, Heavy). a_fall: m/s downwards. 0 = too slow to be heard
	inline float Weight(float a_ms, float a_fall)
	{
		const float fall = std::max(a_fall, 0.0f);
		const float kmh = a_ms * 3.6f;
		return kmh < kEntryKmh && fall < 2.0f ? 0.0f : std::max(0.9f * kmh + 8.0f * fall, 6.0f);
	}

	// Steps once a frame. What is to be shown at each wheel (0 front, 1 rear), and riding or falling in.
	struct Out
	{
		Splash wheel[2];
		float  entry{ 0.0f };   // > 0: riding or falling in, this heavy ...
		int    entryWheel{ 0 };  // ... at this wheel
	};
	struct State
	{
		float next[2]{ 0.0f, 0.0f };  // s until the wheel's next splash
		float dry{ 1.0f };            // s both wheels have been out of the water
		float sinceEntry{ 1.0f };

		Out Step(const Wheel (&a_wheels)[2], float a_fall, float a_dt)
		{
			Out        out;
			const bool in[2]{ a_wheels[0].depth >= kWet, a_wheels[1].depth >= kWet };
			const bool any = in[0] || in[1];
			sinceEntry += a_dt;
			if (any && dry >= kDryBefore && sinceEntry >= kEntryAgain) {
				out.entryWheel = in[0] ? 0 : 1;
				out.entry = Weight(a_wheels[out.entryWheel].ms, a_fall);
				sinceEntry = out.entry > 0.0f ? 0.0f : sinceEntry;
			}
			dry = any ? 0.0f : dry + a_dt;
			for (int i = 0; i < 2; ++i) {
				next[i] -= a_dt;
				const Splash splash = Of(a_wheels[i]);
				if (splash.kind == kNone) {
					next[i] = i ? 0.06f : 0.0f;  // the rear one starts a little after the front one, so they don't go off together
					continue;
				}
				if (next[i] <= 0.0f) {
					out.wheel[i] = splash;
					next[i] = std::max(next[i], -0.05f) + Every(a_wheels[i]);
				}
			}
			return out;
		}
	};
}
