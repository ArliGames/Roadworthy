#pragma once

// Build 247 (two players' wishes, agreed with Arli): "Riding Camera: Free / Follow / Steer" on the tape, for the view from outside.
//   Free    as it always was, and how it comes: the view points where the player left it, whatever the bike does.
//   Follow  the view turns with the bike. Looking around still works, and a moment later it swings back behind the bike.
//   Steer   with the gas on, the bike turns to where the view points, as she does walking. The steering keys and the stick go first.
// Numbers only; tested with the real physics by tools\simtest\ridecamera.cpp. Driver.cpp `TurnViewWithBike` and `SteerByView` use them.
// All directions are the game's: rad, 0 = north, growing to the right (clockwise seen from above).

#include <algorithm>
#include <cmath>

namespace RideCamera
{
	enum class Mode { kFree, kFollow, kSteer };

	inline constexpr float kRad = 0.0174532925f;

	inline float Wrap(float a_angle) { return std::remainder(a_angle, 6.2831853f); }  // the shorter way round

	// how much of a_full something has at a_value: none at a_from, all at a_to
	inline float Ramp(float a_value, float a_from, float a_to) { return std::clamp((a_value - a_from) / (a_to - a_from), 0.0f, 1.0f); }

	struct Bike
	{
		float heading{ 0.0f };  // where its nose points
		float course{ 0.0f };   // where it goes; in a slide another way than its nose
		float ahead{ 0.0f };    // m/s, below 0 backing up
		float speed{ 0.0f };    // m/s, over the ground, whichever way
	};

	// where "behind the bike" looks: along its nose, in a slide most of the way over to where it goes, so the slide can be seen
	inline float Behind(const Bike& a_bike)
	{
		const float slip = Wrap(a_bike.course - a_bike.heading);
		const float share = 0.6f * Ramp(a_bike.speed, 2.0f, 5.0f) * (1.0f - Ramp(std::fabs(slip), 60.0f * kRad, 150.0f * kRad));
		return a_bike.heading + slip * share;
	}

	class Follow
	{
	public:
		static constexpr float kAfterLook = 1.5f;   // s the view stays where she looked to, turning with the bike
		static constexpr float kEaseBack = 0.8f;    // s over which the swing back behind the bike comes in
		static constexpr float kBackRate = 1.6f;    // 1/s: how much of the way back in a second, at first
		static constexpr float kBackMost = 130.0f * kRad;  // rad/s
		static constexpr float kLag = 0.22f;        // s the view turns later than the bike: not tied to it

		void Reset() { *this = {}; }

		// the next frame: how far the view is to be turned by itself, rad
		float Step(const Bike& a_bike, float a_view, bool a_looked, float a_dt)
		{
			const float behind = Behind(a_bike);
			if (!(a_dt > 0.0f) || !_going) {  // the first frame, or the game stands still
				_behind = behind;
				_going = a_dt > 0.0f;
				return 0.0f;
			}
			const float turned = std::clamp(Wrap(behind - _behind) / a_dt, -400.0f * kRad, 400.0f * kRad);
			_behind = behind;
			_sinceLook = a_looked ? 0.0f : _sinceLook + a_dt;

			float want = turned * Ramp(a_bike.speed, 0.5f, 2.5f);  // not at a stop: a burnout swings the bike in front of a still view
			const float back = Ramp(a_bike.ahead, 1.5f, 4.0f) * Ramp(_sinceLook, kAfterLook, kAfterLook + kEaseBack);  // not backing up either
			if (back > 0.0f) {
				float way = Wrap(behind - a_view);
				if (std::fabs(way) > 150.0f * kRad && way * _rate < 0.0f && std::fabs(_rate) > 5.0f * kRad) {
					way -= std::copysign(6.2831853f, way);  // from the front: go on round the side it began with
				}
				want += std::clamp(way * kBackRate, -kBackMost, kBackMost) * back;
			}
			_rate += (want - _rate) * (1.0f - std::exp(-a_dt / kLag));
			return _rate * a_dt;
		}

		float Rate() const { return _rate; }

	private:
		float _behind{ 0.0f };
		float _rate{ 0.0f };
		float _sinceLook{ kAfterLook + kEaseBack };  // at the start of a ride it goes behind the bike as soon as she rides off
		bool  _going{ false };
	};

	class Steer
	{
	public:
		static constexpr float kTurnRate = 4.0f;          // 1/s: how fast the bike is to turn for each rad it points beside the view
		static constexpr float kAhead = 0.18f;            // s: the turn going on is taken into account this far ahead, so it doesn't go too far
		static constexpr float kLeast = 30.0f * kRad;     // rad/s: what steering all the way over is taken for when it turns the bike slower (a crawl)

		void Reset() { _side = 0.0f; }

		// -1 (right) to 1 (left), as DriveInput has it. a_turning: how fast the bike turns now, a_full: how fast it would steered all the way over (rad/s)
		float Step(float a_heading, float a_view, float a_turning, float a_full)
		{
			float way = Wrap(a_view - a_heading);
			if (std::fabs(way) > 140.0f * kRad) {  // the view looks back: it goes on round the side it began with
				if (_side == 0.0f) {
					_side = std::copysign(1.0f, way);
				}
				way = _side * std::fabs(way);
			} else {
				_side = std::fabs(way) > 90.0f * kRad ? std::copysign(1.0f, way) : 0.0f;
			}
			const float turn = (way - a_turning * kAhead) * kTurnRate;
			return std::clamp(-turn / std::max(a_full, kLeast), -1.0f, 1.0f);
		}

	private:
		float _side{ 0.0f };
	};
}
