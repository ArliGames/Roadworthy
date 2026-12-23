#pragma once

#include <cmath>
#include <cstdint>

// Build 145 (PROGRESS.md section 6, 6b, step 4; Arli: "Build it"): a bike that lies too deep in water to get on is lost. Its engine is full of water and
// breaks, and 3 hours of the game's time later the bike stands by the cave near Red Rocket, where the quest's old motorcycle stood. Emergency Recovery may bring it earlier. Numbers only; Driver.cpp
// WatchLost does it. Tested by tools\simtest\lost.cpp.
namespace WaterLost
{
	inline constexpr int           kHours = 3;  // build 147, Arli (145 and 146: 24): about what a walk home would take
	inline constexpr float         kKeepOff = 3.0f;  // m: not while she stands that near the spot, the bike would appear in her
	inline constexpr std::uint32_t kWorld = 0x3C;    // the Commonwealth

	// Build 146, Arli's idea (145: on the ramp of the Red Rocket Truck Stop, inside its build area): by the cave south of it, where the quest's old motorcycle
	// stands until it's repaired (Quest.cpp kPlaces) and the rideable one after that. Nothing can be built there: the nearest box of the build area ends 4 m
	// away. The body's place (metres) and turn (w x y z) are those of the repaired bike once it has settled, worked out and checked by tools\simtest\repair.cpp.
	inline constexpr float kAt[3]{ -1002.0679f, 1102.6792f, 101.5577f };
	inline constexpr float kTurn[4]{ 0.6558f, -0.0191f, 0.0220f, -0.7544f };

	// what Driver.cpp sees twice a second
	struct Seen
	{
		float days{ 0.0f };     // the game's days passed
		bool  riding{ false };
		bool  busy{ false };    // she is at work on it, or about to get on
		bool  drawn{ false };   // its area is loaded and it has its model: only then is its depth known
		bool  atRest{ false };
		float depth{ 0.0f };    // m, from the wheels' bottom to the water's surface
		float tooDeep{ 1.25f }; // m: from here on she can't get on (Mount)
		bool  nearSpot{ false };
	};
	enum class Next
	{
		kNothing,
		kLost,  // it has just been lost: tell her, break the engine
		kBack   // its time is up: to the cave with it
	};

	struct Bike
	{
		float due{ -1.0f };  // the game's days passed when it's back; below 0 = it isn't lost. In the co-save

		bool Lost() const { return due >= 0.0f; }
		void Found() { due = -1.0f; }  // brought back, or she got on after all
		void Restore(float a_due) { due = std::isfinite(a_due) ? a_due : -1.0f; }

		Next Step(const Seen& a_seen)
		{
			constexpr float kDays = kHours / 24.0f;
			if (a_seen.riding || a_seen.busy) {
				return Next::kNothing;
			}
			if (!Lost()) {
				if (!a_seen.drawn || !a_seen.atRest || !(a_seen.depth > a_seen.tooDeep)) {
					return Next::kNothing;
				}
				due = a_seen.days + kDays;
				return Next::kLost;
			}
			if (due > a_seen.days + kDays) {
				due = a_seen.days + kDays;  // the game's days don't go back, so this isn't a time of this game: never longer than kHours
			}
			return a_seen.days >= due && !a_seen.nearSpot ? Next::kBack : Next::kNothing;
		}
	};
}
