#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

// Build 198: the controller shakes with the bike (Arli, 2026-12-24: "Controller rumble, good one ... you're right about the settings option toggle"; felt at
// the desk first with tools\rumble\feel.py, then: "Build it at Normal"). A shake means that something happens: the engine starts, the rear tyre spins,
// a knock from the ground, a landing, a crash, a part breaking, a pop of the flame. No hum all the time: it tires the hand and hides the rest.
// The big motor is the slow, heavy one, the small one quick and light; both 0 to 1. What is strongest at a moment counts, as the game does it with all
// its shakes (its guns: 0.6 to 1 for 0.15 to 0.3 s). The settings tape makes it weaker or switches it off ("Controller Rumble").
// Numbers only, no game headers: tools\simtest\rumble.cpp tests it with the real physics. Driver.cpp UpdateRumble hands them to the game.
namespace Rumble
{
	inline constexpr float kNormal = 0.8f, kLow = 0.5f;  // all of it times this: Arli's "Normal" at the desk, and (build 199) the tape's "Low", a bit under the desk's "Soft"

	inline constexpr float kSpinFrom = 0.8f, kSpinFull = 2.4f;     // m/s the rear tyre's surface is faster than the road; pulling away flat out it gets to 2.4
	inline constexpr float kLockedSpin = 1.4f;                     // build 202: the rear tyre locked by the hand brake buzzes like one spinning this fast, half as strong as at the full
	inline constexpr float kKnockSlow = 0.3f;                      // m/s: a wheel pushed up no faster than this is no knock (braking, pulling away, a slope)
	inline constexpr float kKnockFrom = 0.015f, kKnockFull = 0.16f;  // m it is pushed up beyond that. On Arli's recorded rides, rough ones, 3.4 a second, half of them over 0.06
	inline constexpr float kKnockKmh = 6.0f;                       // slower than this no knocks: pushing off, standing
	inline constexpr float kKnockSec = 0.09f, kKnockRest = 0.13f;  // so long, and from one to the next at least so long, or they run together
	inline constexpr float kSettle = 0.25f;                        // so long after a landing or a crash the wheels' own knocks are part of it
	inline constexpr float kLandKmh = 6.0f, kLandFullKmh = 40.0f;  // km/h it comes down with; the landing's sound begins at 20
	inline constexpr float kCrashKmh = 12.0f, kCrashFullKmh = 40.0f;  // km/h it takes away; the crash's sound begins at 12 too
	inline constexpr float kLeast = 0.03f;                         // less than this is nothing

	struct Level
	{
		float big{ 0.0f };
		float small{ 0.0f };

		void Most(float a_big, float a_small)
		{
			big = std::max(big, a_big);
			small = std::max(small, a_small);
		}
	};

	enum Moment : int
	{
		kStart,  // the engine starts
		kSpin,
		kBurnout,
		kKnock,
		kLanding,
		kCrash,  // also somebody ridden into
		kBreak,
		kPop,
		kMoments
	};
	inline constexpr const char* kNames[kMoments]{ "engine started", "tyre spinning", "burnout", "knocks", "landings", "crashes", "parts broken", "pops" };

	inline float Share(float a_x, float a_from, float a_full) { return std::clamp((a_x - a_from) / (a_full - a_from), 0.0f, 1.0f); }
	inline float Fade(float a_t, float a_long, float a_power = 1.0f) { return a_t >= a_long ? 0.0f : std::pow(1.0f - std::max(a_t, 0.0f) / a_long, a_power); }

	// how each of them goes, a_t seconds after it began and by how hard it was (0 to 1); as felt at the desk. a_long: when it is over
	inline Level Shape(Moment a_what, float a_hard, float a_t, float& a_long)
	{
		const float t = a_t, h = a_hard;
		switch (a_what) {
		case kStart:
			a_long = 0.7f;
			return { t < 0.14f ? 0.55f : 0.3f * Fade(t - 0.14f, 0.56f), 0.25f * Fade(t, 0.7f) };
		case kKnock:
			a_long = kKnockSec;
			return { 0.18f + 0.37f * h, 0.35f * (0.18f + 0.37f * h) };
		case kLanding:  // the desk's small one at a fifth, its big one at the full
			a_long = 0.18f + 0.22f * h;
			return { (0.375f + 0.625f * h) * Fade(t, a_long, 0.5f), (0.04f + 0.56f * h) * Fade(t, a_long) };
		case kCrash:
			a_long = 0.3f + 0.2f * h;
			return { (0.6f + 0.4f * h) * Fade(t, a_long, 0.4f), (0.6f + 0.4f * h) * Fade(t, a_long, 0.4f) };
		case kBreak:
			a_long = 0.36f;
			return t < 0.14f ? Level{ 0.85f, 0.7f } : t < 0.22f ? Level{} : Level{ 0.55f, 0.4f };
		case kPop:
			a_long = 0.08f;
			return { 0.0f, 0.5f * h };
		default:
			a_long = 0.0f;
			return {};
		}
	}

	struct Ride
	{
		bool  on{ false };       // she rides, with the controller, and it is switched on
		float strength{ kNormal };
		bool  engine{ false };   // it runs
		bool  ground{ false };   // a wheel is on it
		float kmh{ 0.0f };
		float spin{ 0.0f };      // m/s, Vehicle::WheelSpin
		float burnout{ 0.0f };   // 0 to 1, Vehicle::Burnout
		float wheel[2]{};        // m, how far each is pushed in, Vehicle::WheelCompression; below 0 = hanging
		float stepped{ 0.0f };   // s the physics went on in this frame, 0 = no step: the wheels are where they were
	};

	class Shaker
	{
	public:
		int   count[kMoments]{};  // of this ride, for the log; the spinning ones: how often it began
		Level most{};

		// Something happened, that hard (0 to 1). Nothing while it is off. A stronger one of the same kind takes the place of one still going on.
		void Begin(Moment a_what, float a_hard = 1.0f)
		{
			auto& o = _going[a_what];
			if (!_on || (o.t >= 0.0f && o.hard > a_hard && o.t < 0.1f)) {
				return;
			}
			o = { 0.0f, std::clamp(a_hard, 0.0f, 1.0f) };
			++count[a_what];
		}

		void Landed(float a_ms)
		{
			if (const float kmh = a_ms * 3.6f; kmh >= kLandKmh) {
				Begin(kLanding, Share(kmh, kLandKmh, kLandFullKmh));
				_quiet = kSettle;
			}
		}

		// The crash going on has taken away this much so far (m/s; 0 = there is none). It grows for a few steps: the shake grows with it, but begins once.
		void Crashing(float a_ms)
		{
			const float kmh = a_ms * 3.6f;
			if (kmh <= 0.0f) {
				_crash = -1.0f;
			} else if (kmh >= kCrashKmh) {
				const float hard = Share(kmh, kCrashKmh, kCrashFullKmh);
				if (_crash < 0.0f) {
					Begin(kCrash, hard);
				} else if (hard > _crash && _going[kCrash].t >= 0.0f) {
					_going[kCrash].hard = std::max(_going[kCrash].hard, hard);
				}
				_crash = std::max(_crash, hard);
				_quiet = kSettle;
			}
		}

		// one frame: how strongly each motor turns now
		Level Step(const Ride& a_r, float a_dt)
		{
			if (a_r.on != _on) {  // afresh; but an engine that ran already doesn't start when the player takes the controller up
				const bool ran = _engine;
				*this = {};
				_on = a_r.on;
				_engine = ran;
			}
			if (!a_r.on) {
				_engine = a_r.engine;
				return {};
			}
			if (a_r.engine && !_engine) {
				Begin(kStart);
			}
			_engine = a_r.engine;
			Knocks(a_r, a_dt);

			Level now;
			for (int i = 0; i < kMoments; ++i) {
				auto& o = _going[i];
				if (o.t < 0.0f) {
					continue;
				}
				float      end;
				const auto l = Shape(static_cast<Moment>(i), o.hard, o.t, end);
				if (o.t >= end) {
					o.t = -1.0f;
					continue;
				}
				now.Most(l.big, l.small);
				o.t += a_dt;
			}

			// the rear tyre spins: more, the faster; standing on the brake it goes over into the burnout's, which throbs
			const float x = a_r.engine && a_r.ground ? Share(a_r.spin, kSpinFrom, kSpinFull) : 0.0f;
			if (x > 0.0f) {
				const float b = std::clamp(a_r.burnout, 0.0f, 1.0f);
				if (_spun <= 0.0f) {
					++count[kSpin];
				}
				_spun = 0.3f;
				if (b >= 0.5f && _burn <= 0.0f) {
					++count[kBurnout];
				}
				_burn = b > 0.0f ? _burn + a_dt : 0.0f;
				const float throb = static_cast<int>(_burn * 9.0f) % 2 ? 0.42f : 0.32f;
				now.Most((1.0f - b) * 0.18f * x + b * throb * x, (1.0f - b) * 0.55f * std::pow(x, 0.7f) + b * std::min(0.6f, 0.25f + 0.5f * _burn) * x);
			} else {
				_spun -= a_dt;
				_burn = 0.0f;
			}

			now = { std::min(now.big, 1.0f) * a_r.strength, std::min(now.small, 1.0f) * a_r.strength };
			now.big = now.big < kLeast ? 0.0f : now.big;
			now.small = now.small < kLeast ? 0.0f : now.small;
			most.Most(now.big, now.small);
			return now;
		}

	private:
		struct One
		{
			float t{ -1.0f };  // s since it began, < 0 = it isn't there
			float hard{ 0.0f };
		};

		// the ground pushing a wheel up quickly: a rock, a curb, a hole's far edge
		void Knocks(const Ride& a_r, float a_dt)
		{
			_rest -= a_dt;
			_quiet -= a_dt;
			if (a_r.stepped <= 0.0f) {
				return;
			}
			// how far, not how fast: the speed from one frame to the next depends on how long the frame was (a small ridge felt twice as hard at 165 as at 30)
			float up = 0.0f;
			for (int i = 0; i < 2; ++i) {
				const float now = std::max(a_r.wheel[i], 0.0f);
				_slow[i] = _known && _quiet <= 0.0f ? std::min(now, _slow[i] + kKnockSlow * a_r.stepped) : now;
				up = std::max(up, now - _slow[i]);
			}
			_known = true;
			if (up < kKnockFrom || a_r.kmh < kKnockKmh) {
				return;
			}
			const float hard = Share(up, kKnockFrom, kKnockFull);
			if (auto& k = _going[kKnock]; k.t >= 0.0f) {
				k.hard = std::max(k.hard, hard);  // the wheel is still on its way up
			} else if (_rest <= 0.0f) {
				Begin(kKnock, hard);
				_rest = kKnockRest;
			}
		}

		bool  _on{ false };
		bool  _engine{ false };
		bool  _known{ false };   // where the wheels were
		float _slow[2]{};        // m, where each would be had it only been pushed up slowly
		float _rest{ 0.0f };
		float _quiet{ 0.0f };
		float _crash{ -1.0f };
		float _spun{ 0.0f };
		float _burn{ 0.0f };
		One   _going[kMoments]{};
	};
}
