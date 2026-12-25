#pragma once

// Build 16: ride recorder. Keeps the last seconds of every drawn frame while riding in memory (where the rider's body
// was relative to the bike, what the bike and the pose code were doing), and writes them to their own CSV file when
// the key is pressed or when a body point jumps relative to the bike in one frame. Diagnostic only: it reads, it never
// changes anything in the game. Driver.cpp fills one Sample per drawn frame; this file keeps them and writes them out.

#include <cstdint>
#include <string>

namespace Recorder
{
	struct P3
	{
		float x{ 0.0f }, y{ 0.0f }, z{ 0.0f };
	};

	// one drawn frame; positions are in the bike's own model frame (game units; +X the bike's left, +Y backwards: the
	// front is -Y, +Z up; the same frame as the ini's PelvisModel / LeftGripModel / LeftPegModel)
	struct Sample
	{
		std::uint32_t frame{ 0 };  // the game's render frame counter
		double        t{ 0.0 };    // wall clock, s
		float         sinceMount{ 0.0f };
		float         dt{ 0.0f };      // game frame time of this frame, s
		float         wallDt{ 0.0f };  // since the previous sample, s
		// bike
		float speedKmh{ 0.0f };  // along its heading (< 0 reversing)
		float accel{ 0.0f };     // m/s2 along the heading (as the rider's lean spring sees it)
		float throttle{ 0.0f }, brake{ 0.0f }, steerIn{ 0.0f }, steerDeg{ 0.0f };
		float roll{ 0.0f }, pitch{ 0.0f }, leanTarget{ 0.0f }, yawRate{ 0.0f };
		std::int8_t wheels{ 0 }, wheelsNear{ 0 };
		float compF{ 0.0f }, compR{ 0.0f };  // suspension compression, m (< 0: wheel hanging)
		float airborne{ 0.0f };              // s without wheel contact
		// rider, as drawn (bike frame)
		P3 pelvis, chest, head, lHand, rHand, lFoot, rFoot;
		P3 lGrip, rGrip;          // where the grips were (they turn with the fork)
		P3 playerPos, actorRoot;  // her position (on the seat) and her 3D root
		P3 camera;
		// pose code
		float         weight{ 0.0f };
		float         mLean{ 0.0f }, mLift{ 0.0f }, mRoll{ 0.0f }, speedLean{ 0.0f };  // riding-motion springs (deg, m, deg, deg)
		float         armShortL{ 0.0f }, armShortR{ 0.0f }, legShortL{ 0.0f }, legShortR{ 0.0f };  // last solve, units
		std::uint16_t changedAfterWrite{ 0 };  // posed bones whose local transform no longer matched what we wrote
		char          points[8]{};             // where the frame update (F) and the pose (digits) ran this frame, in order
		std::int32_t  ccState{ -1 };           // character controller state (raw; field not verified for this game version)
		float         fallTime{ 0.0f };
		std::uint32_t ccFlags{ 0 };
		bool          inserting{ false };  // fusion core going in (the right hand follows the insert, not its grip)
		bool          moving{ false };     // build 184: a movement of getting on or off is running (every point moves on purpose)
		bool          gotOff{ false };     // build 79b: a frame of the seconds after she got off (the recorder keeps going a little)
		bool          valid{ false };      // bike and rider bones were there
		// filled in by Push
		float jump{ 0.0f };     // largest move of a body point relative to the bike since the previous frame, units
		std::int8_t jumpPoint{ -1 };
	};

	struct Config
	{
		bool  enabled{ true };
		float keySec{ 10.0f };     // the key saves this many seconds back
		bool  autoSave{ true };
		float jumpUnits{ 6.0f };   // a body point moving more than this relative to the bike in one frame saves
		float beforeSec{ 2.0f };   // automatic saves: seconds before and after the jump
		float afterSec{ 1.0f };
		int   maxAuto{ 5 };        // automatic saves per game session
		float gapSec{ 10.0f };     // between automatic saves
		std::string header;        // extra comment lines for the file (the ini's model points)
	};

	void Configure(const Config& a_cfg);
	void Clear();                          // a new ride: forget earlier frames
	void Push(const Sample& a_sample);     // one per drawn frame while riding and for 2 s after getting off (main thread)
	void Tick(double a_now);               // every frame (main thread): finishes an automatic save once its time is up
	// the key: writes the last keySec seconds now; returns the number of frames saved (0 = nothing recorded)
	int SaveLast(double a_now);
}
