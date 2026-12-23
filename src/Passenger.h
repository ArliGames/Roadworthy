#pragma once

#include "RiderPose.h"

#include <cmath>

// Build 158: a simple ride-along (Arli: "I wonder if we can have a simple ride-along on the back behind the player"). Whoever travels with her gets on behind
// her and off with her. Who may, where they sit and how they hold on: numbers only, tested by tools\simtest\passenger.cpp, drawn by tools\posing\passenger.py.
// Driver.cpp finds them, has the game leave them alone meanwhile and puts them in their place each frame.
namespace Passenger
{
	using Rider::Params;
	using Rider::Targets;
	using Rider::Xf;
	using VMath::Vec3;

	// ------------------------------------------------------------------ who, and when

	inline constexpr float  kNearM = 4.5f;        // this close to the bike they get on ...
	inline constexpr float  kUpDownM = 1.8f;      // ... on about its level ...
	inline constexpr float  kStandsMS = 0.6f;     // ... while it stands, or nearly (2 km/h)
	inline constexpr double kLookEverySec = 0.25;
	inline constexpr double kAgainSec = 4.0;      // nobody gets on right after someone had to get off
	inline constexpr double kLetGoSec = 1.0;      // the game should leave them alone within a frame or two; if it doesn't, they stay where they are
	inline constexpr float  kTakenM = 3.0f;       // moved this far from where they were put a frame ago: the game (a script, a quest) has taken them

	struct Who
	{
		bool  companion{ false };  // in the game's faction of those who travel with her
		bool  told{ false };       // told to wait, or sent home
		bool  up{ false };         // alive, not bleeding out, not knocked down
		bool  busy{ false };       // sitting, leaning, lying, at something
		bool  talks{ false };      // in the middle of saying something: left alone by the game, the line and its subtitle would never end
		bool  swims{ false };
		bool  fights{ false };     // in combat, or the weapon out
		bool  armor{ false };      // in power armor
		float away{ 0.0f };        // from the bike (m)
		float above{ 0.0f };
	};

	// why not, or nullptr when they get on
	inline const char* WhyNot(const Who& a_who)
	{
		if (!a_who.companion) return "not her companion";
		if (a_who.told) return "told to wait";
		if (!a_who.up) return "down";
		if (a_who.armor) return "in power armor";
		if (a_who.swims) return "swimming";
		if (a_who.busy) return "sitting or at something";
		if (a_who.talks) return "still saying something";
		if (a_who.fights) return "fighting, or the weapon still out";
		if (a_who.away > kNearM || std::fabs(a_who.above) > kUpDownM) return "too far";
		return nullptr;
	}

	// A body like hers: the same bones (Driver.cpp looks for them) in about the same size. Super mutants have the bones too, but not the size.
	inline bool SameSize(float a_leg, float a_arm)
	{
		const auto about = [](float a_is, float a_hers) { return a_is > 0.85f * a_hers && a_is < 1.15f * a_hers; };
		return about(a_leg, 63.5f) && about(a_arm, 18.0f);  // hip to ankle, and the upper arm (game units, skeleton.nif)
	}

	// ------------------------------------------------------------------ how they sit (the bike's model units: x left, y back, z up)

	inline constexpr Vec3 kPelvis{ 0.0f, 53.0f, 77.0f };  // on the front of the tail, 24 behind her; its top is at 70
	inline constexpr Vec3 kFoot{ 22.0f, 40.0f, 28.5f };   // the ends of the frame's lower rails

	// Their hands: on the sides of her waist, seen from her second spine bone as she is posed this frame, so they go with her into a curve.
	inline constexpr float kHandSide = 13.0f;
	inline constexpr float kHandFront = -1.0f;
	inline constexpr float kHandUp = -3.0f;
	inline constexpr float kHandTilt = 0.314f;  // the fingers point forward and this far down (rad)

	struct Waist
	{
		Vec3 at;     // her second spine bone
		Vec3 up;     // up her back
		Vec3 right;  // her right, square to it
	};

	// where it is as she sits still, for when she isn't there (putting a core in)
	inline Waist WaistAtRest(const Xf& a_bike)
	{
		return { a_bike.t + a_bike.R * (Vec3{ 0.0f, 26.8f, 84.2f } * a_bike.s), a_bike.R * Vec3{ 0.0f, -0.213f, 0.977f }, a_bike.R * Vec3{ -1.0f, 0.0f, 0.0f } };
	}

	inline Waist WaistOf(const Xf& a_spine2, const Vec3& a_leftThigh, const Vec3& a_rightThigh)
	{
		Waist      w;
		const Vec3 across = a_rightThigh - a_leftThigh;
		w.at = a_spine2.t;
		w.up = a_spine2.R.Col(0).Normalized();
		w.right = (across - w.up * VMath::Dot(across, w.up)).Normalized();
		return w;
	}

	// a_bike: the bike's model space in the world. Fills in what the hands and feet aim for, and the seat.
	inline void Aim(Targets& a_t, const Xf& a_bike, const Waist& a_her)
	{
		const auto at = [&](const Vec3& a_p) { return a_bike.t + a_bike.R * (a_p * a_bike.s); };
		const Vec3 front = VMath::Cross(a_her.up, a_her.right);
		a_t.pelvis = at(kPelvis);
		for (int side = 0; side < 2; ++side) {  // 0 = left
			const float m = side == 0 ? 1.0f : -1.0f;
			const Vec3  out = a_her.right * -m;
			a_t.peg[side] = at({ kFoot.x * m, kFoot.y, kFoot.z });
			a_t.grip[side] = a_her.at + out * kHandSide + front * kHandFront + a_her.up * kHandUp;
			a_t.gripAxis[side] = a_her.up * std::cos(kHandTilt) + front * std::sin(kHandTilt);
			a_t.handOut[side] = out;
		}
	}

	// a_hers: her own posture; what isn't named here is the same for both
	inline Params Posture(Params a_hers)
	{
		a_hers.leanForwardDeg = 17.0f;
		a_hers.hipsBackDeg = 6.0f;
		a_hers.kneeOut = 1.0f;
		a_hers.elbowOut = 0.5f;  // clear of her own elbows in a tight turn
		a_hers.palmGap = 1.2f;       // flat on her side ...
		a_hers.fingerDownDeg = 22.0f;  // ... the fingers bent round it
		a_hers.fingers = false;      // as a hand hangs, not closed round a grip
		return a_hers;
	}
	inline constexpr float kHerSway = 0.5f;  // the share of her leaning forward and back (speeding up, braking) they take part in
}
