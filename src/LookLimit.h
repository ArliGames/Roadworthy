#pragma once
#include <algorithm>
#include <cmath>

// Build 81b: how far she can look while riding seen through her own eyes. Arli (build 80e): "tighten up the viewing camera so we don't
// ever end up seeing the cut-off arms": the game's first-person meshes end at her upper arms, and their open ends come into view when she
// looks far aside and down (tools\posing\first_person_ride\open_ends.py). Looking level she can still look all the way aside, where
// they never show; the further down she looks, the less far aside (in a straight line, to sideDown when all the way down).
// Nothing here moves the view without the look controls. Up and down follow them within their own limits, and the side is kept inside
// the edge for how far down she looks: looking down at the edge brings the view in along it, turning aside there stops the turn
// (build 104; build 81b stopped looking down at the edge instead). All angles in radians; down is + down, aside + right.
namespace LookLimit
{
	struct Limits
	{
		float side;      // aside, looking level or up
		float sideDown;  // aside, looking all the way down (no more than side)
		float up;
		float down;
	};

	// how far aside she can look at this much down
	inline float SideAt(const Limits& a_l, float a_down)
	{
		if (a_down <= 0.0f || a_l.down <= 0.0f || a_l.sideDown >= a_l.side) {
			return a_l.side;
		}
		const float t = std::min(a_down / a_l.down, 1.0f);
		return a_l.side + (a_l.sideDown - a_l.side) * t;
	}

	// one frame's look, moved by the look controls to (a_aside, a_down), kept inside the limits (build 104, Arli, of build 81b's: holding
	// the right stick to the lower left or right at the edge, "the camera doesn't move until I roll it around to the upper section").
	// Up and down as the controls moved them, within their own limits; then the side kept inside the edge for that much down. A look
	// held at the edge stays put; one left outside by an ini change (F10) is put back inside, at the nearest limit.
	inline void Clamp(const Limits& a_l, float& a_aside, float& a_down)
	{
		a_down = std::clamp(a_down, -a_l.up, a_l.down);
		const float s = SideAt(a_l, a_down);
		a_aside = std::clamp(a_aside, -s, s);
	}
}
