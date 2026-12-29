#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// Build 226: when the injector in the handlebar's grips works (Mods.h): she has lost a quarter of her whole health within the last three seconds, whatever
// did it, and then not again for a minute (Arli, 2026-12-28: "if you take a certain amount of damage in under a certain amount of time"). In the fights of all of
// Arli's rides so far, half cost 26 points or less in their worst three seconds, nine of 38 more than 85. Numbers only (tools\simtest\mods.cpp); times are the game's, so they stretch while Jet slows time.
class Injector
{
public:
	static constexpr float kShare = 0.25f;    // of her whole health
	static constexpr float kWithin = 3.0f;    // seconds
	static constexpr float kPause = 60.0f;    // seconds until it can work again

	void Reset() { *this = {}; }  // a ride begins: what she lost before doesn't count

	// every frame of a ride; true: now
	bool Step(float a_health, float a_whole, float a_dt)
	{
		if (!(a_dt > 0.0f) || !(a_whole > 0.0f) || !std::isfinite(a_health)) {
			return false;
		}
		_pause = std::max(_pause - a_dt, 0.0f);
		_since += a_dt;
		if (_since >= kStep || !_begun) {  // the most she had in each tenth of a second
			const int steps = _begun ? std::min(static_cast<int>(_since / kStep), static_cast<int>(kSlots)) : static_cast<int>(kSlots);
			for (int i = 0; i < steps; ++i) {
				_at = (_at + 1) % kSlots;
				_most[_at] = a_health;
			}
			_since = _begun ? std::fmod(_since, kStep) : 0.0f;
			_begun = true;
		}
		_most[_at] = std::max(_most[_at], a_health);
		lost = *std::ranges::max_element(_most) - a_health;
		if (_pause > 0.0f || a_health <= 0.0f || lost < a_whole * kShare) {
			return false;
		}
		_pause = kPause;
		return true;
	}

	float lost{ 0.0f };  // within the last three seconds; for the log and the pump

private:
	static constexpr float       kStep = 0.1f;
	static constexpr std::size_t kSlots = static_cast<std::size_t>(kWithin / kStep + 0.5f);

	std::array<float, kSlots> _most{};
	std::size_t               _at{ 0 };
	float                     _since{ 0.0f };
	float                     _pause{ 0.0f };
	bool                      _begun{ false };
};

// Build 227: the Medic Pump, with the values of the game's own (PA_MedicPumpScript): hit with less than half her health left, a Stimpak, then not again for five
// seconds. A hit is seen by her health going: at least a fiftieth of it within the last three seconds, so radiation doesn't count.
class Pump
{
public:
	static constexpr float kUnder = 0.5f;
	static constexpr float kHit = 0.02f;
	static constexpr float kPause = 5.0f;
	static constexpr float kEmpty = 60.0f;  // she had none: it looks again after this

	void Reset() { _pause = 0.0f; }
	void Empty() { _pause = kEmpty; }

	// a_lost: Injector's
	bool Step(float a_health, float a_whole, float a_lost, float a_dt)
	{
		_pause = std::max(_pause - std::max(a_dt, 0.0f), 0.0f);
		if (_pause > 0.0f || !(a_whole > 0.0f) || !(a_health > 0.0f) || a_health >= a_whole * kUnder || a_lost < a_whole * kHit) {
			return false;
		}
		_pause = kPause;
		return true;
	}

private:
	float _pause{ 0.0f };
};
