#pragma once

#include "VMath.h"

#include <algorithm>
#include <cmath>

// Build 157: riding into people and creatures (agreed with Arli, PROGRESS.md section 6, 7). Small ones and people are knocked aside and hurt by the speed, big
// ones stop the bike like a wall. Only who is against her, and the wild radstag: settlers, companions and everyone else she rides through as before, so no ride
// through a settlement ever does harm. Numbers only here, tested by tools\simtest\ram.cpp; Driver.cpp looks who is there and does it with the game's own hit and
// its own knock-down (what an explosion does to them).
namespace Ram
{
	using VMath::Vec3;

	enum class What
	{
		kNothing,  // she rides through, as up to build 156
		kKnock,
		kWall
	};

	struct Who
	{
		bool out{ false };       // dead, down already, or not really there
		bool hostile{ false };   // the game's own answer: would it fight her?
		bool creature{ false };  // ActorTypeCreature
		bool stag{ false };      // ActorTypeRadStag: wild, belongs to nobody
		bool fixed{ false };     // turrets, vertibirds: no
		int  size{ 1 };          // the race's: 0 small (radroach, dog), 1 medium (people, ghouls, super mutants), 2 large (brahmin, power armor), 3 (deathclaw)
	};

	inline What Of(const Who& a_who)
	{
		if (a_who.out || a_who.fixed) {
			return What::kNothing;
		}
		if (a_who.size >= 2) {
			return a_who.hostile || a_who.creature ? What::kWall : What::kNothing;  // a brahmin is in the way whoever it belongs to
		}
		return a_who.hostile || a_who.stag ? What::kKnock : What::kNothing;
	}
	inline bool Hurts(const Who& a_who) { return a_who.hostile || a_who.stag; }

	// ------------------------------------------------------------------ how hard
	inline constexpr float kFromKmh = 15.0f;    // towards them; slower she rides through, as before
	inline constexpr float kAgain = 2.0f;       // s before the same one can be hit again
	inline constexpr float kFullKmh = 55.0f;    // the speeds below are shares of this one: flat out on a road without the boost
	inline constexpr float kHurt = 60.0f;       // health taken at that speed...
	inline constexpr float kHurtShare = 0.15f;  // ... and this share of all the health it has when well, so it counts at every level
	inline constexpr float kThrow = 0.65f;      // the body flies off with this share of the bike's speed

	inline float Energy(float a_kmh) { return a_kmh < kFromKmh ? 0.0f : (a_kmh / kFullKmh) * (a_kmh / kFullKmh); }
	inline float Damage(float a_kmh, float a_fullHealth) { return Energy(a_kmh) * (kHurt + kHurtShare * std::clamp(a_fullHealth, 0.0f, 5000.0f)); }
	inline float Throw(float a_speed) { return std::min(a_speed * kThrow, 14.0f); }  // m/s
	// what it does to the bike: the share of its speed it loses, and the damage (percent, shared out like a head-on blow's)
	inline float Slows(int a_size) { return a_size <= 0 ? 0.03f : 0.12f; }
	inline float Wear(float a_kmh, int a_size) { return Energy(a_kmh) * (a_size <= 0 ? 0.3f : 1.5f); }

	// ------------------------------------------------------------------ where
	// The room someone takes up: a box turned with them (metres). a_yaw: the game's heading, clockwise from north (+Y)
	struct Box
	{
		Vec3  middle;
		Vec3  half;
		float s{ 0.0f }, c{ 1.0f };

		static Box Make(const Vec3& a_feet, float a_yaw, const Vec3& a_min, const Vec3& a_max)
		{
			Box b;
			b.s = std::sin(a_yaw);
			b.c = std::cos(a_yaw);
			const Vec3 m = (a_min + a_max) * 0.5f;
			b.half = (a_max - a_min) * 0.5f;
			b.middle = a_feet + Vec3{ m.x * b.c + m.y * b.s, -m.x * b.s + m.y * b.c, m.z };
			return b;
		}
		Vec3 In(const Vec3& a_at) const  // the world's spot as seen from the box
		{
			const Vec3 d = a_at - middle;
			return { d.x * c - d.y * s, d.x * s + d.y * c, d.z };
		}
		Vec3 Out(const Vec3& a_in) const { return middle + Vec3{ a_in.x * c + a_in.y * s, -a_in.x * s + a_in.y * c, a_in.z }; }
		// its nearest spot to one outside; false = that one is inside
		bool Nearest(const Vec3& a_at, Vec3& a_spot) const
		{
			const Vec3 p = In(a_at);
			const Vec3 q{ std::clamp(p.x, -half.x, half.x), std::clamp(p.y, -half.y, half.y), std::clamp(p.z, -half.z, half.z) };
			a_spot = Out(q);
			return (p - q).Length() > 1e-4f;
		}
	};

	// the bike with her on it, seen from above: a line from the rear wheel to the front one with room around it
	inline constexpr float kBack = -0.95f, kFront = 1.05f, kRound = 0.33f;
	inline constexpr float kTall = 1.6f;  // above the ground the wheels stand on

	// How far the bike is from someone, seen from above (m, 0 = touching). a_at: its middle, a_ahead: where it points
	inline float Gap(const Box& a_box, const Vec3& a_at, const Vec3& a_ahead)
	{
		const Vec3 ahead = Vec3{ a_ahead.x, a_ahead.y, 0.0f }.Normalized();
		const Vec3 a = a_box.In(a_at + ahead * kBack), b = a_box.In(a_at + ahead * kFront);
		const float hx = a_box.half.x, hy = a_box.half.y;
		// does the line cross it?
		float      from = 0.0f, to = 1.0f;
		const auto slab = [&](float p, float d, float h) {
			if (std::fabs(d) < 1e-6f) {
				return std::fabs(p) <= h;
			}
			const float u = (-h - p) / d, v = (h - p) / d;
			from = std::max(from, std::min(u, v));
			to = std::min(to, std::max(u, v));
			return from <= to;
		};
		if (slab(a.x, b.x - a.x, hx) && slab(a.y, b.y - a.y, hy)) {
			return 0.0f;
		}
		const auto corner = [](const Vec3& p, const Vec3& u, const Vec3& v) {  // a spot's distance from the line
			const float dx = v.x - u.x, dy = v.y - u.y;
			const float t = std::clamp(((p.x - u.x) * dx + (p.y - u.y) * dy) / std::max(dx * dx + dy * dy, 1e-6f), 0.0f, 1.0f);
			return std::hypot(p.x - u.x - dx * t, p.y - u.y - dy * t);
		};
		const auto end = [&](const Vec3& p) { return std::hypot(std::max(std::fabs(p.x) - hx, 0.0f), std::max(std::fabs(p.y) - hy, 0.0f)); };
		float      best = std::min(end(a), end(b));
		for (const float x : { -hx, hx }) {
			for (const float y : { -hy, hy }) {
				best = std::min(best, corner({ x, y, 0.0f }, a, b));
			}
		}
		return std::max(best - kRound, 0.0f);
	}

	// are they at the same height? a_ground: where the wheels stand (world z)
	inline bool Level(const Box& a_box, float a_ground)
	{
		return a_box.middle.z + a_box.half.z > a_ground + 0.05f && a_box.middle.z - a_box.half.z < a_ground + kTall;
	}

	// km/h the bike comes at them; one at its side is passed, not hit
	inline float Closing(const Box& a_box, const Vec3& a_at, const Vec3& a_speed)
	{
		const Vec3 to{ a_box.middle.x - a_at.x, a_box.middle.y - a_at.y, 0.0f };
		const Vec3 flat{ a_speed.x, a_speed.y, 0.0f };
		return (to.Length() < 0.2f ? flat.Length() : VMath::Dot(flat, to.Normalized())) * 3.6f;
	}

	// where the game's knock-down pushes from: behind them as the bike comes, and low, so they go forwards and up
	inline Vec3 From(const Box& a_box, const Vec3& a_speed)
	{
		return a_box.middle - Vec3{ a_speed.x, a_speed.y, 0.0f }.Normalized() * 2.0f - Vec3{ 0.0f, 0.0f, 0.9f };
	}
}
