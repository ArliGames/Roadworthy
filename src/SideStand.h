#pragma once

#include "VMath.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Build 234: parked, the bike leans on its side stand with the front wheel turned (a player's wish on Nexus, and Arli had it in mind too: "We do have the bike standing perfectly
// upright all the time"; PROGRESS.md section 6). The stand was in the bike's mesh, folded back along the frame, and is now a piece of its own (tools\nifsplit\add_stand.py; the bolt it turned on in builds 234 and 235 is gone, Arli).
// Getting on and off takes no longer than before: the bike comes upright under her hands, the bars straighten as she takes the grips, and the stand folds once her foot has left the
// ground beside it. Only how the bike is drawn: the physics balances it upright as before, and that is what is saved. Numbers only here, tested by tools\simtest\sidestand.cpp;
// Driver.cpp UpdateStand looks at the ground and leans the bike, AnimateParts turns the bars and swings the stand.
namespace SideStand
{
	using VMath::Mat3;
	using VMath::Quat;
	using VMath::Vec3;

	constexpr float kRad = 0.01745329f;

	// ------------------------------------------------------------------ the stand in the bike's model (units; x left, y back, z up from the ground), as add_stand.py has it
	inline constexpr Vec3  kPivot{ 23.420f, 10.598f, 24.850f };  // where it turns
	inline constexpr Vec3  kSole{ 0.454f, 24.138f, 0.978f };     // the middle of its sole, folded, from there
	inline constexpr float kForwardDeg = 20.0f;                  // down it stands this far past straight down, towards the front
	inline constexpr float kSplayDeg = 24.2f;                    // and this far out
	inline constexpr float kAlongDeg = -3.294f;                  // folded it lies a little askew along the frame

	// ------------------------------------------------------------------ the bike on it
	inline constexpr float kLeanDeg = 8.0f;                      // to the left, on flat ground
	inline constexpr float kBarsDeg = 25.0f;                     // the bars and the wheel turned to the left
	inline constexpr float kLeastDeg = 3.0f, kMostDeg = 12.0f;   // the lean where the ground at the stand is higher or lower than under the wheels; past these the stand
	inline constexpr float kSplayLeast = 6.0f, kSplayMost = 44.0f;  // stands steeper or flatter, so far, and where that won't do the bike stays upright, as up to build 233
	inline constexpr float kNearly = 2.1f;                       // build 237: ... but for this much (3 cm): the ground is rough all over, and nobody sees the foot a little over it or in it, but a bike
	                                                             // that stands upright on ground that looks flat (Arli; and no further over than kMostDeg)
	inline constexpr float kSpotX = 34.8f, kSpotY = 3.3f;        // where the ground is looked at: under the sole on flat ground
	inline constexpr float kSteepest = 0.8f;                     // the height of the ground's normal: no steeper than 37 degrees

	inline float Smooth(float a_x) { const float x = std::clamp(a_x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

	// how the stand is turned, in the model: a_out 0 folded, 1 down. It keeps close to the frame until it is past straight down: her foot may stand beside it.
	inline Mat3 Turn(float a_out, float a_splayDeg)
	{
		const float splay = a_splayDeg * Smooth((a_out - 0.55f) / 0.45f);
		return (Quat::AxisAngle({ 0, 1, 0 }, -splay * kRad) * Quat::AxisAngle({ 1, 0, 0 }, -(90.0f + kForwardDeg) * a_out * kRad) * Quat::AxisAngle({ 0, 0, 1 }, kAlongDeg * a_out * kRad)).ToMat3();
	}

	// the middle of the sole, the stand down and the bike leaning, over the line its wheels stand on
	inline Vec3 Sole(float a_leanDeg, float a_splayDeg) { return Quat::AxisAngle({ 0, 1, 0 }, a_leanDeg * kRad).ToMat3() * (kPivot + Turn(1.0f, a_splayDeg) * kSole); }

	// the ground at that spot, seen from the bike standing upright
	struct Ground
	{
		bool  seen{ false };
		float high{ 0.0f };   // units over the line the wheels stand on
		float slope{ 0.0f };  // how much higher it gets to the left, for each unit
		float up{ 1.0f };     // the height of its normal in the world
	};
	struct Stands
	{
		bool  ok{ false };
		float leanDeg{ 0.0f }, splayDeg{ kSplayDeg };
		float over{ 0.0f };  // its sole over the ground (units, - = in it): 0, or up to kNearly
	};
	inline Stands Find(const Ground& a_ground)
	{
		if (!a_ground.seen || a_ground.up < kSteepest) {
			return {};
		}
		const auto over = [&](float a_lean, float a_splay) {  // the sole's height over the ground
			const Vec3 at = Sole(a_lean, a_splay);
			return at.z - a_ground.high - a_ground.slope * (at.x - kSpotX);
		};
		const auto between = [](float a_low, float a_high, const auto& a_over) {  // a_over goes from above the ground to below it, or the other way round
			const bool falls = a_over(a_low) > 0.0f;
			for (int i = 0; i < 24; ++i) {
				const float middle = (a_low + a_high) * 0.5f;
				((a_over(middle) > 0.0f) == falls ? a_low : a_high) = middle;
			}
			return (a_low + a_high) * 0.5f;
		};
		if (over(kLeastDeg, kSplayDeg) < 0.0f) {  // the ground is high there: the stand flatter
			if (const float in = over(kLeastDeg, kSplayMost); in < 0.0f) {
				return in < -kNearly ? Stands{} : Stands{ true, kLeastDeg, kSplayMost, in };
			}
			return { true, kLeastDeg, between(kSplayDeg, kSplayMost, [&](float a_splay) { return over(kLeastDeg, a_splay); }) };
		}
		if (over(kMostDeg, kSplayDeg) > 0.0f) {  // low: the stand steeper
			if (const float above = over(kMostDeg, kSplayLeast); above > 0.0f) {
				return above > kNearly ? Stands{} : Stands{ true, kMostDeg, kSplayLeast, above };
			}
			return { true, kMostDeg, between(kSplayLeast, kSplayDeg, [&](float a_splay) { return over(kMostDeg, a_splay); }) };
		}
		return { true, between(kLeastDeg, kMostDeg, [&](float a_lean) { return over(a_lean, kSplayDeg); }), kSplayDeg };
	}

	// ------------------------------------------------------------------ when
	// During a movement of getting on or off (MountMove::Way, in the movement's own time, which runs backwards getting off): parked before the first of the two, ridden after the second.
	// The bike leans while a hand is on it (away from her on its right: she takes it a little sooner there, and lets go of it a little sooner), the bars turn as her hands take or leave
	// the grips (on its left she bends over the bike right where the turned grip is: there they are straight while she does, and the wheel falls to the side last), and the stand swings past inside of her left foot while that stands on the ground: on its way to the peg the foot goes right through where the stand is down.
	struct Times
	{
		float lean[2], stand[2], bars[2];
	};
	inline constexpr Times kTimes[]{
		{ { 0.50f, 0.95f }, { 0.95f, 1.25f }, { 0.85f, 1.35f } },  // on, from behind
		{ { 0.80f, 1.25f }, { 1.22f, 1.55f }, { 0.42f, 0.80f } },  // from the left
		{ { 0.60f, 1.05f }, { 1.22f, 1.55f }, { 1.35f, 2.00f } },  // from the right
		{ { 0.60f, 1.15f }, { 1.25f, 1.60f }, { 0.05f, 0.45f } },  // off, to the left
		{ { 0.40f, 0.90f }, { 1.25f, 1.60f }, { 1.35f, 1.85f } },  // to the right
	};
	inline constexpr int   kWays = 5;
	inline constexpr float kSwingSec = 0.35f, kLeanSec = 0.45f, kBarsSec = 0.45f;  // without a movement: the stand first, then the bike onto it with the bars

	struct Now
	{
		bool  ridden{ false };
		int   way{ -1 };          // the movement that is running, or none
		bool  off{ false };       // it is one of getting off
		float t{ 0.0f };          // its time (s)
		bool  still{ false };     // both wheels on the ground and at rest
		bool  touches{ false };   // both wheels on the ground, or asleep there
		bool  moves{ false };     // something moves it
		bool  placed{ false };    // put here since the last frame, or seen for the first time: then it stands on its stand at once
		bool  wait{ false };      // not now
		bool  hasStand{ false };  // its model has one
	};

	class Stand
	{
	public:
		Stands stands;           // how it stands here, once looked at
		int    looks{ 0 };       // how often it has been
		bool   told{ false };    // for the log

		// a_look: the ground at the spot, as a Ground
		template <class Look>
		void Update(const Now& a_now, float a_dt, const Look& a_look)
		{
			_fresh = (_fresh || a_now.placed || !a_now.hasStand) && !a_now.ridden && !a_now.wait;  // (no model: it has been away, or its area is loading)
			if (a_now.placed || !a_now.hasStand || (a_now.ridden && a_now.way < 0)) {
				Forget();
				if (!a_now.hasStand || a_now.ridden) {
					return;
				}
			}
			if (a_now.ridden) {
				const auto& times = kTimes[a_now.way];
				const auto  parked = [&](const float (&a_from)[2]) { return std::clamp((a_from[1] - a_now.t) / (a_from[1] - a_from[0]), 0.0f, 1.0f); };
				if (a_now.off) {
					if (!looks) {
						LookNow(a_look);
					} else if (stands.ok && looks == 1 && a_now.t < times.stand[1]) {  // the bike may still have rolled a little
						if (const auto first = std::exchange(stands, {}); LookNow(a_look), !stands.ok) {
							stands = first;
						}
					}
					if (stands.ok) {
						_out = std::max(_out, parked(times.stand));
						_over = std::max(_over, parked(times.lean));
						_bars = std::max(_bars, parked(times.bars));
					}
				} else {
					_out = std::min(_out, parked(times.stand));
					_over = std::min(_over, parked(times.lean));
					_bars = std::min(_bars, parked(times.bars));
				}
				return;
			}
			if (a_now.wait) {
				return;
			}
			const bool up = a_now.moves;
			if (!up && !stands.ok && (_fresh ? a_now.touches : a_now.still)) {
				_since += a_dt;
				if (!looks || (!_seen && looks < kMostLooks && _since > kLookAgainSec)) {
					LookNow(a_look);
				}
				if (stands.ok && _fresh) {
					_out = _over = _bars = 1.0f;
				}
				_fresh = _fresh && !_seen;
			}
			const float way = up ? -1.0f : 1.0f;
			const auto  go = [&](float& a_part, float a_sec, bool a_may) {
				if (stands.ok && a_may) {
					a_part = std::clamp(a_part + way * a_dt / a_sec, 0.0f, 1.0f);
				}
			};
			go(_out, kSwingSec, !up || _over < 0.3f);
			go(_over, kLeanSec, up || _out > 0.7f);
			go(_bars, kBarsSec, up || _out > 0.7f);
			if (up && _out <= 0.0f) {
				Forget();
			}
		}

		float Out() const { return Smooth(_out); }
		float Over() const { return Smooth(_over); }                              // 0 upright, 1 on the stand
		float Lean() const { return Over() * stands.leanDeg * kRad; }             // rad, + = left
		float Bars() const { return Smooth(_bars); }                              // 0 as they are steered, 1 turned
		bool  Parked() const { return _out >= 1.0f && _over >= 1.0f && _bars >= 1.0f; }

	private:
		static constexpr int   kMostLooks = 20;       // nothing there at all may mean that the ground isn't loaded yet
		static constexpr float kLookAgainSec = 0.5f;

		void Forget()
		{
			stands = {};
			looks = 0;
			told = _seen = false;
			_out = _over = _bars = _since = 0.0f;
		}
		template <class Look>
		void LookNow(const Look& a_look)
		{
			const Ground ground = a_look();
			++looks;
			_since = 0.0f;
			_seen = ground.seen;
			stands = Find(ground);
		}

		bool  _fresh{ true }, _seen{ false };
		float _out{ 0.0f }, _over{ 0.0f }, _bars{ 0.0f }, _since{ 0.0f };  // each evenly in time
	};
}
