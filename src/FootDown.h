#pragma once

#include "VMath.h"

#include <algorithm>
#include <cmath>

// Build 160: a foot on the ground at a stop (Arli's idea: "the leg going to the ground and the bike tilting slightly when coming to a stop", then "Build it at 6°";
// PROGRESS.md section 6, 7). When the bike comes to rest it tips a little to her left, over its tyres, and she stands on the front of that foot; pulling away it
// straightens and the foot goes back to its peg. Build 165 (Arli: "lag behind slightly when beginning to move forward, as sort of a slight push-off from the ground"):
// pulling away the front of the foot stays on its spot while the bike rolls on, the heel comes up until the leg is at its full length, then it swings to the peg. Only how the bike is drawn and how she is posed: the physics stands upright as before, so nothing slides and
// nothing of it is in a save. Numbers only here, tested by tools\simtest\footdown.cpp; Driver.cpp UpdateStand looks at the ground, RiderPose.cpp poses the leg.
namespace FootDown
{
	using VMath::Vec3;

	constexpr float kUnits = 69.99125f;  // the game's units in a metre

	// ------------------------------------------------------------------ her leg (units; her skeleton, sitting as the mod seats her)
	inline constexpr float kHipSide = 6.6f;    // the hip joint from the bike's middle plane
	inline constexpr float kHipHigh = 72.0f;   // above the ground, the bike upright
	inline constexpr float kLeg = 63.54f;      // hip to ankle, straight
	inline constexpr float kStraight = 0.98f;  // of that she uses standing: the knee stays bent by 23 degrees ...
	inline constexpr float kStretched = 0.99f; // ... and 16 where the ground is as low as she can reach
	// the boot, stiff, rolls over the front of its sole as the heel comes up (measured on the Vault suit's boot by tools\posing\foot_down\boot.py)
	inline constexpr float kSole = 6.75f;      // the ankle above the ground, the sole flat
	inline constexpr float kToe = 16.1f;       // from the ankle to that front, and ...
	inline constexpr float kToeDown = 20.5f;   // ... how many degrees below the ankle's level it lies then
	inline constexpr float kToesOut = 0.27f;   // the toes point forwards and this much outwards (of 1)
	inline constexpr float kMaxTip = 30.0f;    // degrees the heel comes up at most standing still (a spot lower than that won't do) ...
	inline constexpr float kHeelMost = 60.0f;  // ... and ever

	// the ankle, from where the front of the sole is, with the heel up by a_tip degrees. a_toes: along the ground; a_n: the ground's normal
	inline Vec3 AnkleFrom(float a_tip, const Vec3& a_toes, const Vec3& a_n)
	{
		const float f = (kToeDown + a_tip) * 0.01745329f;
		return a_toes * (-kToe * std::cos(f)) + a_n * std::max(kSole, kToe * std::sin(f));
	}

	struct Heel
	{
		float tip{ 0.0f };      // degrees up
		bool  reaches{ true };  // false: the leg is too short for that spot whatever the heel does
	};
	// how far the heel comes up, at the least, for a leg of a_leg from the hip. a_hip: the hip from where the front of the sole is
	inline Heel HeelFor(const Vec3& a_hip, const Vec3& a_toes, const Vec3& a_n, float a_leg)
	{
		const float back = -VMath::Dot(a_hip, a_toes);
		const float over = VMath::Dot(a_hip, a_n);
		const float most = std::sqrt(back * back + over * over);
		const float need = (VMath::Dot(a_hip, a_hip) + kToe * kToe - a_leg * a_leg) / (2.0f * kToe);
		const bool  can = need <= most;
		const float tip = (std::atan2(over, back) - (can ? std::acos(std::max(need / std::max(most, 1e-3f), -1.0f)) : 0.0f)) * 57.29578f - kToeDown;
		return { std::clamp(tip, 0.0f, kHeelMost), can && tip <= kHeelMost };
	}

	// ------------------------------------------------------------------ where the foot stands
	// The bike is 22 units wide on each side where her leg comes down, and a loop of its frame went right through her shin with the leg hanging straight. So she
	// slides over on the seat a little, the knee turned out: then next to nothing of the bike shows through (tried with her skinned leg and the bike's mesh).
	// Where the front of the sole goes (up to build 164 the ankle's place was kept, 34 and 6: the same stand on level ground):
	inline constexpr float kOut = 37.2f;       // units from the line the wheels stand on, and ...
	inline constexpr float kAhead = 17.4f;     // ... ahead of the hip
	inline constexpr float kHipsOver = 5.0f;   // her hips towards that foot
	inline constexpr float kKneeOut = 2.0f;    // the knee points forwards 1, out this much
	inline constexpr float kHighest = 0.20f; // m the ground there may be over the wheels' (a kerb)

	// m: the lowest the ground may be there against the wheels' for her foot to reach it, at this tilt (+, towards that foot); > 0 = not even level ground
	inline float Lowest(float a_tiltDeg, float a_hipHigh = kHipHigh)
	{
		const float t = a_tiltDeg * 0.01745329f;
		const Vec3  ankle = AnkleFrom(kMaxTip, { kToesOut, std::sqrt(1.0f - kToesOut * kToesOut), 0.0f }, { 0, 0, 1 });  // outwards, ahead, up
		const float ahead = kAhead + ankle.y;
		const float side = kOut + ankle.x - ((kHipSide + kHipsOver) * std::cos(t) + a_hipHigh * std::sin(t));
		const float hip = a_hipHigh * std::cos(t) - (kHipSide + kHipsOver) * std::sin(t);
		const float leg = kLeg * kStretched;
		return (hip - std::sqrt(std::max(leg * leg - side * side - ahead * ahead, 0.0f)) - ankle.z) / kUnits;
	}

	struct Spot
	{
		bool  seen{ false };   // there is ground there, and nothing solid between the bike and the foot
		float high{ 0.0f };    // m over the wheels' ground
		Vec3  normal{ 0, 0, 1 };
	};
	inline bool Good(const Spot& a_spot, float a_tiltDeg)
	{
		return a_spot.seen && a_spot.normal.z > 0.82f && a_spot.high <= kHighest && a_spot.high >= Lowest(a_tiltDeg);  // not on anything steeper than 35 degrees
	}

	// ------------------------------------------------------------------ when, and how it moves
	inline constexpr float kWait = 0.12f;      // s the bike stands before the foot leaves its peg (from brake to throttle she keeps it up)
	inline constexpr float kGrace = 0.25f;     // s without a wheel's touch or the like before it's lifted: a wobble isn't pulling away
	inline constexpr float kDown = 0.5f;       // s from peg to ground ...
	inline constexpr float kUp = 0.32f;        // ... and back, backing up, for a burnout or when she never got it down
	inline constexpr float kLookAgain = 0.5f;  // s: neither side will do: when to look again

	// build 165, pulling away. At full throttle the foot lets go after a third of a second, the bike 35 to 40 cm on
	inline constexpr float kPushWait = 0.1f;    // s of throttle before the bike begins to straighten: upright, her leg is too short for the ground
	inline constexpr float kStraighten = 0.6f;  // s the bike takes for that
	inline constexpr float kLetGo = 50.0f;      // the heel up by so many degrees: the foot leaves the ground ...
	inline constexpr float kSwing = 0.42f;      // ... and is on its peg so many s later

	inline float Smooth(float a_x) { const float x = std::clamp(a_x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

	// The way back to the peg, in the bike's own axes: on from where and how the ankle was moving (behind the bike, for a moment), and down onto the peg from
	// outside and above. a_u: 0 it has just left the ground .. 1 on the peg; a_going: units in the whole time
	inline Vec3 SwingAnkle(const Vec3& a_from, const Vec3& a_going, const Vec3& a_peg, const Vec3& a_out, const Vec3& a_up, float a_u)
	{
		const float u = std::clamp(a_u, 0.0f, 1.0f);
		const float v = 1.0f - u;
		const float wide = std::sin(3.14159265f * u);
		const Vec3  land = a_up * -14.0f - a_out * 8.0f;
		return a_from * (v * v * (1.0f + 2.0f * u)) + a_going * (u * v * v) + a_peg * (u * u * (3.0f - 2.0f * u)) - land * (u * u * v) + a_out * (4.0f * wide * wide);
	}

	struct Now
	{
		bool  mayStand{ false };  // she is riding, and no core is going in
		bool  standing{ false };  // the physics holds the bike still
		bool  pulling{ false };   // throttle or brake (it backs up)
		bool  pushing{ false };   // of these, the throttle alone, with an engine that runs: it pulls away forwards
		bool  atOnce{ false };    // she has only just got on
		float tiltDeg{ 0.0f };
	};

	// a_look(side, a_spot): what is on the ground on that side (0 left, 1 right)
	class Stand
	{
	public:
		int   side{ -1 };     // whose foot: 0 left, 1 right, -1 both on the pegs
		float down{ 0.0f };   // 0 on the peg .. 1 on the ground; the tilt goes with it
		float high{ 0.0f };   // m: the ground under that foot, over the wheels', eased
		Vec3  normal{ 0, 0, 1 };
		// build 165
		bool  planted{ false };  // it stands: its spot stays where it is in the world, whatever the bike does (Driver.cpp keeps it)
		float swing{ -1.0f };    // 0 .. 1 on its way from there back to the peg; < 0 = it isn't
		float pushed{ 0.0f };    // s she has been pushing off

		// How it was posed this frame, in the bike's own axes: the ankle, the foot, what the heel turns about, and how far it is up. The swing goes on from there.
		void Posed(const Vec3& a_ankle, const VMath::Mat3& a_foot, const Vec3& a_axis, const Heel& a_heel)
		{
			if (planted) {
				_now = { a_ankle, a_foot, a_axis, a_heel, true };
			}
		}
		Vec3 From() const { return _now.ankle; }
		Vec3 Going() const { return _going * _back; }
		// the foot as it left the ground, its heel going on up for a moment
		VMath::Mat3 Foot() const
		{
			const float v = 1.0f - std::clamp(swing, 0.0f, 1.0f);
			return VMath::Quat::AxisAngle(_now.axis, _turning * _back * (1.0f - v) * v * v * 0.01745329f).ToMat3() * _now.foot;
		}

		bool Tried() const { return side < 0 && _look > 0.0f; }  // looked, and neither side will do
		// the bike's tilt, rad, + = left
		float Tilt(float a_tiltDeg) const { return side < 0 ? 0.0f : (side == 0 ? 1.0f : -1.0f) * down * a_tiltDeg * 0.01745329f; }

		template <class Look>
		void Update(const Now& a_now, float a_dt, bool a_moving, const Look& a_look)
		{
			if (!a_now.mayStand || a_now.tiltDeg <= 0.0f) {
				*this = {};  // at once, as everything else about getting off and the core
				return;
			}
			if (!a_now.standing) {
				_look = 0.0f;  // the next stop is another place
			}
			_stood = a_now.standing ? _stood + a_dt : 0.0f;
			_gone = a_now.standing ? 0.0f : _gone + a_dt;
			_look -= a_dt;
			if (planted) {
				Follow();
			}
			_lastDt = a_dt;
			if (planted) {
				const bool other = a_now.pulling && !a_now.pushing;  // backing up, a burnout, no engine: up at once, as ever
				const bool rolls = !a_now.standing && !a_now.pushing && _gone >= kGrace;
				const bool out = !a_now.standing && (!_now.heel.reaches || _now.heel.tip > kLetGo);
				pushed = a_now.pushing ? pushed + a_dt : 0.0f;
				if (other || rolls || out || (pushed > 0.0f && down <= 0.0f)) {
					planted = false;
					swing = 0.0f;
					_back = other ? kUp : kSwing;
					_upright = other ? kUp : kStraighten;
				} else {
					Ease(pushed > kPushWait ? 0.0f : 1.0f, kStraighten, a_dt);  // a short touch of the throttle: she stays as she is
					return;
				}
			}
			if (swing >= 0.0f) {
				swing = std::min(swing + a_dt / _back, 1.0f);
				Ease(0.0f, _upright, a_dt);
				if (swing >= 1.0f && down <= 0.0f) {
					*this = {};
				}
				return;
			}

			bool want = side >= 0 && !a_now.pulling && _gone < kGrace;
			if (side < 0 && a_now.standing && !a_now.pulling && (a_now.atOnce || _stood >= kWait) && _look <= 0.0f) {
				for (const int one : { 0, 1 }) {  // her left if it will do: the side she gets off
					Spot spot;
					a_look(one, spot);
					if (Good(spot, a_now.tiltDeg)) {
						side = one;
						high = spot.high;
						normal = spot.normal;
						down = a_now.atOnce ? 1.0f : 0.0f;
						_rate = 0.0f;
						want = true;
						break;
					}
				}
				if (side < 0) {
					_look = kLookAgain;
				}
			} else if (side >= 0 && want && (a_moving || down < 1.0f)) {
				Spot spot;  // the bike still rolls a little, and the spot with it
				a_look(side, spot);
				if (Good(spot, a_now.tiltDeg)) {
					high += std::clamp(spot.high - high, -a_dt, a_dt);  // 1 m/s: over an edge the foot doesn't jump
					normal = (normal + (spot.normal - normal) * std::min(1.0f, 10.0f * a_dt)).Normalized();
				} else {
					want = false;
				}
			}
			if (side < 0) {
				return;
			}
			Ease(want ? 1.0f : 0.0f, want ? kDown : kUp, a_dt);
			if (want && down >= 1.0f) {
				planted = true;
				_now = _before = {};
				_going = {};
				_turning = 0.0f;
			} else if (!want && down <= 0.0f) {
				*this = {};
			}
		}

	private:
		struct Pose
		{
			Vec3        ankle;
			VMath::Mat3 foot;
			Vec3        axis{ 1, 0, 0 };
			Heel        heel;
			bool        have{ false };
		};
		// how fast the ankle and the heel move against the bike, from one frame's pose to the next, evened out over a few
		void Follow()
		{
			if (_now.have && _before.have && _lastDt > 0.0f) {
				const float share = std::min(1.0f, _lastDt / 0.04f);
				_going = _going + ((_now.ankle - _before.ankle) * (1.0f / _lastDt) - _going) * share;
				_turning += ((_now.heel.tip - _before.heel.tip) / _lastDt - _turning) * share;
				if (const float fast = _going.Length(); fast > 200.0f) {
					_going = _going * (200.0f / fast);
				}
				_turning = std::clamp(_turning, 0.0f, 200.0f);
			}
			_before = _now;
		}
		// from rest to rest in a_seconds, speeding up for half of it and slowing down for the other half, and never with a jolt when it turns round midway
		void Ease(float a_to, float a_seconds, float a_dt)
		{
			const float most = 4.0f / (a_seconds * a_seconds);
			for (float left = std::min(a_dt, 0.1f); left > 0.0f; left -= kStep) {
				const float h = std::min(left, kStep);
				const float off = a_to - down;
				const float go = std::copysign(std::sqrt(2.0f * most * std::fabs(off)), off);
				const float change = (_rate * off < 0.0f ? 4.0f / (kUp * kUp) : most) * h;  // turned round midway it stops as fast as it can be going
				_rate += std::clamp(go - _rate, -change, change);
				const float by = _rate * h;
				if (std::fabs(by) >= std::fabs(off) && by * off >= 0.0f) {
					down = a_to;
					_rate = 0.0f;
					return;
				}
				down = std::clamp(down + by, 0.0f, 1.0f);
			}
		}
		static constexpr float kStep = 1.0f / 480.0f;

		float _rate{ 0.0f };
		float _stood{ 0.0f };
		float _gone{ 0.0f };
		float _look{ 0.0f };
		Pose  _now, _before;       // how it was posed in the last two frames
		Vec3  _going;              // units a second
		float _turning{ 0.0f };    // degrees a second
		float _lastDt{ 0.0f };
		float _back{ kSwing };     // s the swing takes, and ...
		float _upright{ kUp };     // ... s the bike straightens in meanwhile
	};
}
