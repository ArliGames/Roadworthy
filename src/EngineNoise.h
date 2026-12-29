#pragma once

#include <algorithm>

// Build 211 (Arli: "having the enemies react to the motorcycle sound in the same way it does to other noises in the game"): how loud the engine is to
// whoever would hear it, and when that noise is made anew. The game keeps one noise per character, with a place and a strength, for 2.5 s; only those hostile
// to her listen (anybody, once there is a fight), and they learn where it was, not where she is: they go and look. Its own strengths: normal 50, loud 100
// (a grenade trap; the can chimes 120), very loud 200 (big explosions). Heard outdoors in the open / behind things: 40: 21 m / not at all; 80: 29 / 15;
// 120: 29 / 26 (nothing under 200 goes farther than 29 m, whatever its strength). PROGRESS.md section 6, "Enemies hear the engine".
// The tape's "Engine Sound: Loud" changes nothing here. Numbers only: tools\simtest\enginenoise.cpp tests it with the real physics. Driver.cpp UpdateNoise makes it.
namespace EngineNoise
{
	inline constexpr int   kIdling = 40, kRiding = 80, kFlatOut = 120;  // builds 211 and 212: 50, 100, 150; build 213, Arli: "lets bring down the numbers a bit": a fifth less each
	// Build 227: with the Muffled Exhaust (Mods.h) from half as far, by the game's own sum (6C8580: strength x (1 - distance / 73 m)^2 over 20): 10.6 m, 14.6 m and 15.3 m, and not at all with something in between
	inline constexpr int   kMuffledIdling = 27, kMuffledRiding = 31, kMuffledFlatOut = 32;
	inline constexpr float kFlatOutGas = 0.9f;   // the throttle from here on is flat out; a burnout and the flame's pops are as loud
	inline constexpr float kIdleGas = 0.1f;      // no more than this and slower than that: the engine only idles
	inline constexpr float kIdleKmh = 5.0f;
	inline constexpr float kEverySec = 1.0f;     // made anew this often where the bike is by then: the listeners look every 1 to 5 s
	inline constexpr float kLastsSec = 1.5f;     // something loud and short (a pop, a twist of the throttle) stands for this long

	struct Engine
	{
		bool  on{ false };
		float throttle{ 0.0f };  // 0..1
		float kmh{ 0.0f };
		float burnout{ 0.0f };   // 0..1
		bool  pop{ false };      // one of the flame's pops began
		bool  muffled{ false };  // build 227
	};

	inline int Of(const Engine& a_engine)
	{
		if (!a_engine.on) {
			return 0;
		}
		if (a_engine.throttle >= kFlatOutGas || a_engine.burnout > 0.5f || a_engine.pop) {
			return a_engine.muffled ? kMuffledFlatOut : kFlatOut;
		}
		return a_engine.throttle <= kIdleGas && a_engine.kmh < kIdleKmh ? (a_engine.muffled ? kMuffledIdling : kIdling) : a_engine.muffled ? kMuffledRiding : kRiding;
	}

	class Maker
	{
	public:
		// The strength of the noise to make now, 0 = none this frame: once a second, and at once when it gets louder
		int Step(const Engine& a_engine, float a_dt)
		{
			const int now = Of(a_engine);
			if (!now) {
				*this = {};
				return 0;
			}
			_stands -= a_dt;
			_wait -= a_dt;
			if (now >= _loudest || _stands <= 0.0f) {
				_loudest = now;
				_stands = kLastsSec;
			}
			if (_wait > 0.0f && _loudest <= _made) {
				return 0;
			}
			_wait = kEverySec;
			_made = _loudest;
			return _made;
		}

	private:
		int   _loudest{ 0 };
		int   _made{ 0 };
		float _stands{ 0.0f };
		float _wait{ 0.0f };
	};
}
