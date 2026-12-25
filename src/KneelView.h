#pragma once

#include <algorithm>
#include <cmath>

// Where the fixed camera of the Modify screen stands (build 50), as numbers: measured on the bike's mesh and checked in Blender with the list drawn over it, the
// bike fills the screen from the list to the right edge. Build 193 (agreed with Arli, assets\design\flame_preview.png): kneeling at the bike's left side its tail is
// at the screen's right edge and a pop of the flame ended 60 pixels outside; there the camera is moved over less, and stands so far off that the tip of a pop comes
// to the same place on the screen however wide the player's view is. From the right side nothing changes.
// Numbers only: tools\simtest\kneelview.cpp puts the bike's surfaces and the flame on the screen with it.
namespace KneelView
{
	inline constexpr float kTurn = -0.6109f, kDown = 0.4887f;  // 35 degrees to the left of her, 28 degrees down
	inline constexpr float kAway = 240.0f, kMiddle = 42.0f;    // game units from the bike's middle in the game's 70 degree view, and how high that is
	inline constexpr float kAbove = 7.9f;
	inline constexpr float kDrawnFor = 0.7002f;                // tan(35 degrees): half the width of the 70 degree view
	inline constexpr float kAside = 46.4f, kAsideLeft = 34.0f;  // the camera is moved over so that the bike lands right of the list
	inline constexpr float kPopBack = 104.9f, kPopHigh = 62.1f;  // where the longest flame ends: behind the bike's middle, and how high

	struct Place
	{
		float aside, away;
	};

	// a_list: with the list beside the bike (the quest's repair, build 129, has none: the bike is in the middle)
	inline Place Of(float a_fovDeg, bool a_left, bool a_list)
	{
		const float wide = std::tan(std::clamp(a_fovDeg, 40.0f, 120.0f) * 0.5f * 0.0174533f);
		const float away = kAway * kDrawnFor / wide;  // wider view: closer, so the bike is as big
		if (!a_list || !a_left) {
			return { a_list ? kAside : 0.0f, away };
		}
		// how much nearer to the camera than the bike's middle the pop's tip is; what is over that decides where it is on the screen
		const float nearer = kPopBack * std::sin(-kTurn) * std::cos(kDown) + (kPopHigh - kMiddle) * std::sin(kDown);
		return { kAsideLeft, (kAway - nearer) * kDrawnFor / wide + nearer };
	}
}
