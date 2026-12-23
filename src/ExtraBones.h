#pragma once

#include "RiderPose.h"

// Build 182: bones another mod's skeleton has between two of the game's ("Skeletal Adjustments for CBBE" hangs LLeg_Thigh on LLeg_Thigh_FULL_OFFSET and that on
// Pelvis). Up to build 181 such a body wasn't posed at all: the rider stood on the bike. What lies between is one fixed step for the pose: put onto the bone's own
// place before solving, taken off again before writing it. The game's own skeleton has none, and nothing here is asked then. Numbers only, tested by
// tools\simtest\extrabones.cpp.
namespace ExtraBones
{
	inline constexpr int kMost = 6;  // between two bones; more, or never coming to the one above: not a body we know

	// a_local as seen from the bone a_step ends at, seen from where a_step begins
	inline Rider::Xf Put(const Rider::Xf& a_step, const Rider::Xf& a_local)
	{
		Rider::Xf w;
		w.R = a_step.R * a_local.R;
		w.t = a_step.t + a_step.R * (a_local.t * a_step.s);
		w.s = a_step.s * a_local.s;
		return w;
	}

	// the other way: Off(a_step, Put(a_step, x)) is x
	inline Rider::Xf Off(const Rider::Xf& a_step, const Rider::Xf& a_whole)
	{
		const float s = a_step.s != 0.0f ? a_step.s : 1.0f;
		const auto  back = a_step.R.Transposed();
		Rider::Xf   x;
		x.R = back * a_whole.R;
		x.t = back * (a_whole.t - a_step.t) / s;
		x.s = a_whole.s / s;
		return x;
	}
}
