#pragma once

#include "BikeLook.h"

#include <algorithm>
#include <array>
#include <cmath>

// Build 155: the bike's parts in the HUD while riding, between the health bar and the compass (Arli: "An icon for the bike that shows damaged parts, similar to
// how it's done with the power armor"). As on the power armor's own panel (PAConditionSolid_d.dds has every piece solid and as an outline, and both again in red): a
// good part is solid, a broken one only its outline, and since build 166 one that breaks soon is red, as is a broken one's outline. Numbers only here; Driver.cpp draws it, its outlines are BikeIcon.inc (tools\hudicon).
namespace BikeIcon
{
	inline constexpr std::array<BikeLook::Part, 5> kShown{ BikeLook::kPanels, BikeLook::kEngine, BikeLook::kFrame, BikeLook::kFork, BikeLook::kWheels };  // in the order of BikeIcon.inc

	inline constexpr float kWorks = 50.0f;  // percent: down to here a part works like new (BikeWear::Worn), and looks it
	inline constexpr float kSoon = 20.0f;   // below: it is red and blinks, it breaks soon

	// build 166: about to break, or broken: the game's warning red in place of the HUD's colour
	inline bool Red(float a_condition) { return a_condition < kSoon; }

	// how bright a part's inside is, by its condition in percent: 1 down to half, then darker the worse it works; full again once it is red; broken 0
	inline float Inside(float a_condition)
	{
		return a_condition <= 0.0f ? 0.0f : a_condition >= kWorks || Red(a_condition) ? 1.0f : 0.15f + 0.4f * a_condition / kWorks;
	}
	inline bool Blinks(float a_condition) { return a_condition > 0.0f && a_condition < kSoon; }

	// one slow blink every two seconds, as the core meter's: 1 for most of it, down to 0.2
	inline float Blink(double a_seconds)
	{
		const float u = static_cast<float>(std::fmod(a_seconds, 2.0) / 2.0);
		return u < 0.4f ? 1.0f : u < 0.7f ? 1.0f - 0.8f * (u - 0.4f) / 0.3f : 0.2f + 0.8f * (u - 0.7f) / 0.3f;
	}
}
