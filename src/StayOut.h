#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

// Build 238 (Arli, 2026-12-30: companions who can't ride along "get into fights, downed and then instantly ported back to their homes"; "make it so that they don't want to get into
// fights when you are on the bike and will ignore attacks"): who travels with her stays out of every fight while she rides. Two of the game's own questions are answered for them
// (Driver.cpp, "her companions stay out of fights"); here is who they are, as those questions see them, and how well they keep up, for the log. Numbers only: nothing is
// set on anybody, so nothing of it can be in a save. Tested by tools\simtest\stayout.cpp.
namespace StayOut
{
	inline constexpr int    kMost = 12;       // more than ever travel with her
	inline constexpr double kLookSec = 0.25;  // how often it is seen who is there

	// The questions come from any of the game's threads, the names from the one that updates her: each a number that is only compared, never followed.
	class List
	{
	public:
		void Clear()
		{
			for (int i = 0; i < kMost; ++i) {
				Set(i, 0, 0);
			}
			_her.store(0, std::memory_order_release);
		}
		void Set(int a_i, std::uint64_t a_process, std::uint32_t a_handle)
		{
			_process[a_i].store(a_process, std::memory_order_release);
			_handle[a_i].store(a_handle, std::memory_order_release);
		}
		void Her(std::uint32_t a_handle) { _her.store(a_handle, std::memory_order_release); }

		// may this one be put into a fight? (asked with the part of them that thinks)
		bool HasProcess(std::uint64_t a_process) const
		{
			for (const auto& p : _process) {
				if (a_process && p.load(std::memory_order_acquire) == a_process) {
					return true;
				}
			}
			return false;
		}
		// a_who has noticed a_whom: is nothing to come of it? What is between a companion and herself stays the game's.
		bool Between(std::uint32_t a_who, std::uint32_t a_whom) const
		{
			const auto her = _her.load(std::memory_order_acquire);
			return her && a_who != her && a_whom != her && (HasHandle(a_who) || HasHandle(a_whom));
		}

	private:
		bool HasHandle(std::uint32_t a_handle) const
		{
			for (const auto& h : _handle) {
				if (a_handle && h.load(std::memory_order_acquire) == a_handle) {
					return true;
				}
			}
			return false;
		}
		std::array<std::atomic<std::uint64_t>, kMost> _process{};
		std::array<std::atomic<std::uint32_t>, kMost> _handle{};
		std::atomic<std::uint32_t>                    _her{ 0 };
	};

	// How one of them keeps up on a ride, looked at every kLookSec: how fast they run, how far behind they are, and how often the game brings them up to her. (m, m/s, s)
	struct KeepsUp
	{
		static constexpr float  kNearM = 60.0f;
		static constexpr float  kJumpM = 10.0f;    // so far in one look, faster than anybody runs: moved by the game, not run; brought up if that leaves them less than half as far from her
		static constexpr float  kJumpMS = 45.0f;
		static constexpr double kGapSec = 1.0;     // not there for longer than this: not loaded, or left behind

		double at{ -1.0 };
		float  x{ 0.0f }, y{ 0.0f }, z{ 0.0f }, away{ 0.0f };
		float  run{ 0.0f }, runMost{ 0.0f }, farthest{ 0.0f };
		double there{ 0.0 }, nearHer{ 0.0 }, gone{ 0.0 };
		int    brought{ 0 };
		float  from{ 0.0f };  // how far away they were before they were last brought up

		// true when the game has just brought them up
		bool Look(double a_now, float a_x, float a_y, float a_z, float a_away)
		{
			const double dt = at < 0.0 ? 0.0 : a_now - at;
			bool         up = false;
			if (dt > kGapSec) {
				gone += dt;
				run = 0.0f;
			} else if (dt > 0.0) {
				const float went = std::sqrt((a_x - x) * (a_x - x) + (a_y - y) * (a_y - y) + (a_z - z) * (a_z - z));
				const float speed = went / static_cast<float>(dt);
				if (went > kJumpM && speed > kJumpMS) {
					run = 0.0f;
					if (up = a_away < away * 0.5f; up) {
						++brought;
						from = away;
					}
				} else {
					run += (speed - run) * 0.5f;
					runMost = run > runMost ? run : runMost;
				}
				there += dt;
				nearHer += a_away <= kNearM ? dt : 0.0;
			}
			farthest = a_away > farthest ? a_away : farthest;
			at = a_now;
			x = a_x;
			y = a_y;
			z = a_z;
			away = a_away;
			return up;
		}
	};
}
