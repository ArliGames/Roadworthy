#pragma once

#include <algorithm>

// Build 216 (Arli: "it should wear a bit more, especially with burnouts and drifting"): how fast riding wears the wheels, by how much rubber stays on the
// ground. Up to build 215 only the distance counted, so a burnout standing still cost nothing. Numbers only, tested with the real physics by
// tools\simtest\tyrewear.cpp; Driver.cpp UpdateWear asks each frame. Crashes, landings and shots are BikeWear.h's.
namespace TyreWear
{
	// Rolling wears them half as fast again as the ini's [Wear] WheelsOldKm and WheelsPreWarKm say: 50 and 100 km instead of 75 and 150. A factor
	// here and not new numbers in the ini: players' inis have the old ones written in.
	inline constexpr float kRolling = 1.5f;
	// a metre of tyre dragged over the ground wears as much as this many rolled ones: 10 s of burnout (12.5 m/s) = 1 km
	inline constexpr float kScrubbed = 8.0f;
	// m/s the bike slides sideways in a plain bend, which costs nothing extra
	inline constexpr float kBendSlide = 1.0f;

	// What the tyres do at a moment, from the physics (Vehicle.h)
	struct Tyres
	{
		float speed{ 0.0f };   // m/s of the bike (SpeedMS)
		float spin{ 0.0f };    // m/s the rear tyre turns faster than it rolls (WheelSpin)
		float locked{ 0.0f };  // 0..1 how far the hand brake holds the rear wheel (RearLocked)
		float slide{ 0.0f };   // m/s sideways (SideSlide)
	};

	// metres of tyre dragged over the ground in a second
	constexpr float Scrubbed(const Tyres& a_tyres)
	{
		return std::max(a_tyres.spin, 0.0f) + a_tyres.locked * a_tyres.speed + std::max(a_tyres.slide - kBendSlide, 0.0f);
	}

	// Percent of the wheels gone after a_seconds of that; a_km: the ini's distance for the wheels that are on, 0 = they don't wear
	constexpr float Worn(const Tyres& a_tyres, float a_seconds, float a_km)
	{
		return a_km > 0.0f ? (a_tyres.speed + kScrubbed * Scrubbed(a_tyres)) * a_seconds / 1000.0f * kRolling / a_km * 100.0f : 0.0f;
	}

	// for the log: one ride's
	struct Ride
	{
		float rolled{ 0.0f }, spun{ 0.0f }, locked{ 0.0f }, slid{ 0.0f };  // m
		float worn{ 0.0f }, byScrubbing{ 0.0f };                           // percent, and how much of it wasn't rolling

		constexpr void Add(const Tyres& a_tyres, float a_seconds, float a_km)
		{
			rolled += a_tyres.speed * a_seconds;
			spun += std::max(a_tyres.spin, 0.0f) * a_seconds;
			locked += a_tyres.locked * a_tyres.speed * a_seconds;
			slid += std::max(a_tyres.slide - kBendSlide, 0.0f) * a_seconds;
			const float all = Worn(a_tyres, a_seconds, a_km);
			worn += all;
			byScrubbing += all - Worn({ a_tyres.speed }, a_seconds, a_km);
		}
	};
}
