#pragma once

// Rigid-body box on four raycast suspension points. Engine independent:
// the game side supplies a ray cast function. Units: metres, kg, seconds, Z up.
// Body axes: +X right, +Y forward, +Z up.

#include "Settings.h"
#include "VMath.h"

#include <cstdint>
#include <functional>

namespace Moto
{
	using VMath::Mat3;
	using VMath::Quat;
	using VMath::Vec3;

	struct RayHit
	{
		bool  hit{ false };
		float distance{ 0.0f };  // m from ray start
		Vec3  point;             // m, world
		Vec3  normal{ 0, 0, 1 };
	};

	// cast from a_from to a_to (metres, world); must ignore the vehicle itself and actors
	using RayFn = std::function<RayHit(const Vec3& a_from, const Vec3& a_to)>;

	// What is solid around a sphere (metres, world): fills a_points with the nearest point of every surface within
	// a_radius of a_centre, at most a_max of them, and returns how many. Must ignore the vehicle itself and actors.
	using NearFn = std::function<int(const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max)>;

	struct DriveInput
	{
		float throttle{ 0.0f };  // 0..1
		float brake{ 0.0f };     // 0..1 (brake, then reverse when nearly stopped)
		float steer{ 0.0f };     // -1 right .. +1 left
		bool  handbrake{ false };  // parked: tyres resist rolling as well as sliding
		bool  rearBrake{ false };  // build 202: the hand brake while riding: the rear wheel locked, steering swings the tail out
		bool  loose{ false };      // the ground is dirt, grass, gravel...: the rear tyre spins more easily
		float water{ kDry };       // m, world z of the water's surface where the bike is (build 139); kDry = there is none
		static constexpr float kDry = -1e9f;
		bool  power{ true };       // the engine runs. Without it the brake never turns into reverse, and the bike stays where it stops
	};

	// How well the parts still work, as shares of the settings (build 59): 1 = like new, and then the physics is exactly the old one
	struct PartsWork
	{
		float drive{ 1.0f };     // the engine's force
		float steer{ 1.0f };     // how far the bars turn
		float grip{ 1.0f };      // what the rolling tyres hold
		float topSpeed{ 1.0f };
	};

	struct BodyState
	{
		Vec3 pos;
		Quat rot;
		Vec3 vel;
		Vec3 angVel;  // world space, rad/s
	};

	// counters since the last ResetStats (for the log and the debug readout)
	struct VehicleStats
	{
		std::uint32_t steps{ 0 };
		std::uint32_t wheelRays{ 0 };
		std::uint32_t wheelMisses{ 0 };     // nothing within reach (also normal when airborne)
		std::uint32_t highStartHits{ 0 };   // found only by the fallback ray that starts 1.5 m up
		std::uint32_t floorPushes{ 0 };     // hard floor kept the body out of the ground
		std::uint32_t walls{ 0 };           // wheel steps blocked by an obstacle too tall to climb
		std::uint32_t bumps{ 0 };           // steps in which something solid stopped or turned the body
		float         maxBump{ 0.0f };      // m/s, the hardest of them (speed lost at the contact)
		float         maxOverlap{ 0.0f };   // m, deepest the body was inside something solid
		std::uint32_t sweepCatches{ 0 };    // continuous check stopped a fall through the surface
		std::uint32_t lifts{ 0 };           // body was found below the ground and lifted back up
		std::uint32_t tiltClamps{ 0 };      // roll/pitch limit applied
		float         maxYawRateDeg{ 0.0f };
		float         maxTiltDeg{ 0.0f };   // relative to the ground (or world up in the air)
		float         maxRollRateDeg{ 0.0f };
	};

	// A blow the bike took, for the wear of its parts (build 55). Measured only, nothing in the physics reads it.
	struct Impact
	{
		enum Kind
		{
			kFront,
			kSide,
			kRear,
			kLanding,
			kKinds
		};
		Kind  kind{ kFront };
		float speed{ 0.0f };  // m/s it took away
	};

	class Vehicle
	{
	public:
		static constexpr int kWheels = 4;  // max; 2 wheels: 0 front, 1 rear. 4 wheels: 0 FL, 1 FR, 2 RL, 3 RR

		void Configure(const Settings& a_settings);
		void SetParts(const PartsWork& a_parts) { _parts = a_parts; }
		void Reset(const Vec3& a_pos, float a_bodyYaw);
		void ResetTo(const Vec3& a_pos, const Quat& a_rot);

		// moves the body up to a_z (used when it ended up below the ground) and kills downward velocity
		void LiftTo(float a_z);

		// advances by real frame time with fixed substeps; returns substeps run
		// a_near: what is solid beside the body (empty = nothing is)
		int Advance(float a_frameDt, const DriveInput& a_input, const RayFn& a_ray, const NearFn& a_near = {});

		Vec3 RenderPosition() const
		{
			const Vec3 pos = BalancedPosition();
			if (_standTilt == 0.0f) {
				return pos;
			}
			const Vec3 onGround = pos - BalancedRotation().ToMat3().Col(2) * StandingHeight();  // under the middle, on the line the wheels stand on
			return onGround + StandTilted().ToMat3() * (pos - onGround);
		}
		Quat RenderRotation() const { return _standTilt == 0.0f ? BalancedRotation() : (StandTilted() * BalancedRotation()).Normalized(); }
		// Build 160 (FootDown.h): standing still with her foot on the ground the bike is drawn tipped by this much (rad, + = left) about the
		// line its wheels stand on, so they stay where they are. The physics doesn't know: it balances the bike upright as before.
		void SetStandTilt(float a_tilt) { _standTilt = a_tilt; }
		float StandTilt() const { return _standTilt; }
		Vec3 BalancedPosition() const { return VMath::Lerp(_prev.pos, _cur.pos, _alpha); }  // as the physics has it, at the moment that is drawn
		Quat BalancedRotation() const { return VMath::Slerp(_prev.rot, _cur.rot, _alpha); }
		bool Standing() const { return _standing; }  // the tyres hold it where it is: nothing pressed and all but stopped, or parked

		const BodyState& State() const { return _cur; }
		float            SpeedMS() const { return _cur.vel.Length(); }
		Vec3             Velocity() const { return _cur.vel; }
		int              WheelsInContact() const { return _contacts; }
		float            AirborneSeconds() const { return _noContactTime; }
		bool             IsResting() const;
		// the body's middle above the ground when the bike stands on its springs (0.76 m, where the mesh's wheels end too)
		float            StandingHeight() const { return _s.height * 0.5f + _s.restLength + _s.wheelRadius - _s.mass * _s.gravity / (_numWheels * _s.springK); }
		// how deep the bike is in the water whose surface is at a_surface (world z, m), <= 0 = not in it (build 139)
		float            DepthUnder(float a_surface) const { return a_surface - (_cur.pos.z - StandingHeight()); }
		// where wheel a_i (0 front, 1 rear) ends at the bottom: on the ground, or hanging at full droop (build 140)
		Vec3             WheelBottom(int a_i) const
		{
			const Mat3 R = _cur.rot.ToMat3();
			return _cur.pos + R * _mount[a_i] - R.Col(2) * (_s.restLength + _s.wheelRadius - std::max(_wheelComp[a_i], 0.0f));
		}
		float            RideHeight() const { return _s.height * 0.5f + _s.restLength + _s.wheelRadius * 0.9f; }

		// nullptr when fine, otherwise a reason string: StateProblem's or else FallingProblem's
		const char* SafetyProblem() const;
		// Build 101: split in two. The state can't be right (NaN, over the speed limit) ...
		const char* StateProblem() const;
		// ... or it looks like falling for good (no wheel near the ground for too long, or more than 10 m below the last ground
		// contact), which a real drop also does: the game only puts it back when nothing is below it (Driver.cpp)
		const char* FallingProblem() const;
		float       BelowLastContact() const { return _lastContactZ - _cur.pos.z; }  // m

		const VehicleStats& Stats() const { return _stats; }
		void                ResetStats() { _stats = {}; }
		int                 WheelsNearGround() const { return _near; }

		// the next blow since the last time, if there is one
		bool TakeImpact(Impact& a_out);
		// build 157: knocking someone aside costs this share of the speed. No blow: nothing solid stopped it
		void LoseSpeed(float a_share) { _cur.vel = _cur.vel * (1.0f - a_share); }
		// m/s the crash going on right now has taken away so far, 0 = there is none. For its sound, which can't wait for the Impact
		// (build 58): nearly all of a crash comes in its first two steps.
		float CrashSoFar() const { return _settled && _hitTime >= 0.0f ? _hit.Length() : 0.0f; }

		// current yaw rate (deg/s), roll and pitch (deg) for logging
		float YawRateDeg() const;
		float Alpha() const { return _alpha; }
		Vec3  GroundNormal() const { return _gN; }
		float LeanDeg() const { return _lean * 57.29578f; }
		float TailOutDeg() const { return _drift * 57.29578f; }  // build 121: + = the nose further left than the bike's path
		float SteerAngle() const { return _steerAngle; }  // rad, road wheel angle (+ = left)
		// Build 103: the angle as drawn, between the last two steps by the same alpha as RenderPosition and RenderRotation. Up to
		// build 102 the bars were turned by the last step's angle while the body was drawn between steps, so at 120 steps a second
		// and more frames than that the bars stood still in every frame without a step (every third at 165): the Pip-Boy shake.
		float RenderSteerAngle() const { return _prevSteerAngle + (_steerAngle - _prevSteerAngle) * _alpha; }
		// How hard the tyres are working, for the sounds (measured only, nothing in the physics reads these).
		// Demand: brake or drive force asked for / what the tyres can hold; 1 = the limit, above it they skid.
		float LongDemand() const { return _longDemand; }
		// m/s the bike is sliding sideways (along the ground)
		float SideSlide() const { return _sideSlide; }
		// m/s the rear tyre's surface moves faster than the bike (0 = it rolls)
		float WheelSpin() const { return _spin; }
		// brake and throttle together at a standstill: until the brake is let go the bike is held, and the throttle revs
		// the engine and spins the tyre
		bool HeldWithThrottle() const { return _held; }
		// build 190: how far braking with the throttle open has gone over into that: 0 riding .. 1 held at the standstill
		float Burnout() const { return _burnout; }
		// build 247: how fast the bike would turn now, steered all the way over (rad/s); only told, as Step works it out
		float FullTurnRate() const;
		// Build 202, the hand brake: how far the rear wheel is locked, 0 rolling .. 1 standing still while the bike slides on. With the
		// throttle open it isn't: the engine keeps the tyre spinning (WheelSpin) and the slide going, but not once the bike stands.
		float RearLocked() const { return _locked; }
		bool  HandBrakeOn() const { return _lock > 0.5f; }
		// suspension compression of wheel i in metres (< 0: no ground contact, hanging at full droop)
		float WheelCompression(int a_i) const { return _wheelComp[a_i]; }
		int   NumWheels() const { return _numWheels; }
		float RollDeg() const;
		float PitchDeg() const;

	private:
		Quat StandTilted() const { return Quat::AxisAngle(BalancedRotation().ToMat3().Col(1), -_standTilt); }
		void Step(float a_h, const DriveInput& a_input, const RayFn& a_ray, const NearFn& a_near);

		// Something solid beside the body, too tall for the wheels to climb
		struct Solid
		{
			Vec3  arm;     // from the body centre to the spot on the body that touches (horizontal)
			Vec3  normal;  // away from the obstacle (horizontal)
			float gap;     // m between the two, < 0 = overlapping
		};
		static constexpr int kMaxSolids = 32;

		void NoteHit(const Vec3& a_change);  // something solid changed the speed by this much in this step
		void NoteImpact(Impact::Kind a_kind, float a_speed);

		// a_ground: height of the ground each wheel stands on or is climbing (world z, kNoGround = none)
		static constexpr float kNoGround = -1e9f;
		int  FindSolids(const NearFn& a_near, float a_h, const float (&a_ground)[kWheels], Solid (&a_out)[kMaxSolids]) const;
		void StopAtSolids(const Solid* a_solids, int a_count, float a_h);

		Settings  _s;
		PartsWork _parts;
		Mat3      _invInertiaBody;
		Mat3      _inertiaBody;
		Vec3      _mount[kWheels];
		BodyState _cur;
		BodyState _prev;
		float     _accum{ 0.0f };
		float     _alpha{ 1.0f };
		float     _standTilt{ 0.0f };  // build 160
		bool      _standing{ false };
		float     _steer{ 0.0f };  // smoothed, -1..1
		float     _steerAngle{ 0.0f };
		float     _prevSteerAngle{ 0.0f };  // the step before's, kept with _prev (build 103)
		float     _counterSteer{ 0.0f };    // build 204: rad, how far the bars are drawn turned into a slide (hand brake), on top of the steering
		float     _wheelComp[kWheels]{ -1.0f, -1.0f, -1.0f, -1.0f };
		int       _contacts{ 0 };  // wheels with spring force
		int       _near{ 0 };
		int       _numWheels{ 4 };
		Vec3      _gN{ 0.0f, 0.0f, 1.0f };  // smoothed ground normal
		float     _longDemand{ 0.0f };
		float     _sideSlide{ 0.0f };
		float     _spin{ 0.0f };
		bool      _held{ false };
		float     _burnout{ 0.0f };   // build 190
		float     _rollFrom{ 0.0f };  // m/s when the brake came on with the throttle open, at least the burnout's spin; 0 = not so
		float     _swing{ 0.0f };  // rad/s, how fast the back swings round while held
		float     _drift{ 0.0f };      // build 121: rad, how far the tail is out (the nose further into the turn than the path; + = nose left)
		float     _driftRate{ 0.0f };  // rad/s
		bool      _wasHeld{ false };   // held on the brake last step (letting go of L2 mid-burnout)
		float     _lock{ 0.0f };       // build 202: how far the hand brake is on, 0 .. 1 within a tenth of a second
		float     _locked{ 0.0f };     // ... and how far the rear wheel stands still for it
		bool      _wasLock{ false };   // it was held last step
		float     _lean{ 0.0f };  // rad, smoothed lean target (+ = left)      // wheels that see the ground within reach + probeExtra
		VehicleStats _stats;
		float     _noContactTime{ 0.0f };
		float     _lastContactZ{ 0.0f };

		Vec3   _hit;               // m/s, what the crash going on has taken away so far
		float  _hitTime{ -1.0f };  // s since it began, < 0 = there is none
		float  _hanging{ 0.0f };   // s since a wheel last touched the ground
		bool   _settled{ false };  // a wheel has touched the ground since the bike was put somewhere: being put down is no blow
		Impact _impacts[4];
		int    _impactCount{ 0 };
	};
}
