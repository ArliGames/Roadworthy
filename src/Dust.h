#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Build 203: more dust (Arli, 2026-12-25: "I feel like that's the only thing that's missing when we drive around and especially with the drifting now,
// but I don't want to kill the FPS"). On loose ground big clouds are thrown out to both sides of the front tyre; a sliding or spinning rear tyre throws
// more of its own, and on hard ground only a little smoke. The dust of before (puffs at both tyres, trail, bits) stays as it was: Driver.cpp UpdateDust.
//
// Both are the game's own effects on four points of the mesh (tools\nifsplit\add_dust_clouds.py). What the game does with such points (1807290, 1781330):
// - A puff's size is the effect's own times the point's scale, so the points rest at next to nothing: the game shows them all when it attaches the bike's area.
// - All points of one effect count their puffs together. At a steady frame rate the same point would then let out every one of them (at 60 frames a second
//   the clouds would all go to one side), so which of the two throws to which side is drawn anew each frame.
// - Over 750 particles in the whole scene (iMaxDesired) every effect gets fewer: (750 / count) squared. With all of this on, the bike has about 170.
// Numbers only, no game headers: tools\simtest\dust.cpp tests it. Drawn: tools\dust\preview.py and views.py.
namespace Dust
{
	inline constexpr const char* kCloudNode[]{ "MC_DustCloud1", "MC_DustCloud2" };  // front tyre, ADDN 8 MPSSmokeDustDrift: 7.5 puffs a second each, 3.7 s, up to 4 m across
	inline constexpr const char* kSlideNode[]{ "MC_DustSlide1", "MC_DustSlide2" };  // rear tyre, ADDN 94 MPSSmokeDustGeneric: 12 a second each, 2 s, 1.4 m
	inline constexpr float       kHidden = 0.001f;                                  // a point's scale while it isn't used

	inline constexpr float kCloudLeastKmh = 10.0f;   // no big clouds below this, whatever the ini says: they would hang around the camera
	inline constexpr float kCloudSlideKmh = 12.0f;   // sliding, they begin here
	inline constexpr float kSlideDeg = 12.0f;        // the tail this far out is a slide
	inline constexpr float kSlideHoldSec = 0.25f;    // a slide's dust goes on this long, so it doesn't flicker
	inline constexpr float kHardPulseSec = 0.30f;    // on hard ground one point, on for half of this: a quarter of what a slide on dirt gets

	struct Ride
	{
		bool  dust{ false };   // there can be any: a wheel on dry ground, the bike awake
		bool  loose{ false };  // the ground: dirt, grass, sand ... or hard
		float kmh{ 0.0f };
		float spinKmh{ 0.0f };     // the rear tyre's speed over the road's
		float locked{ 0.0f };      // 0..1, the hand brake
		float tailOutDeg{ 0.0f };
	};

	struct Show
	{
		std::array<bool, 2> cloud{}, slide{};
		float               cloudSize{ kHidden }, slideSize{ kHidden };
	};

	class Clouds
	{
	public:
		Show Update(float a_dt, const Ride& a_r, float a_minKmh)
		{
			const bool slides = a_r.dust && (a_r.spinKmh > 8.0f || (a_r.locked > 0.5f && a_r.kmh > 8.0f) || (std::fabs(a_r.tailOutDeg) > kSlideDeg && a_r.kmh > kCloudSlideKmh));
			_hold = !a_r.dust ? 0.0f : slides ? kSlideHoldSec : std::max(0.0f, _hold - a_dt);
			const bool slide = _hold > 0.0f;
			_pulse = slide ? std::fmod(_pulse + a_dt, kHardPulseSec) : 0.0f;
			const float from = std::max(kCloudLeastKmh, slide ? std::min(kCloudSlideKmh, a_minKmh) : _cloud ? 0.8f * a_minKmh : a_minKmh);
			_cloud = a_r.dust && a_r.loose && a_r.kmh > from;
			_draw = _draw * 1664525u + 1013904223u;

			Show s;
			s.cloud = { _cloud, _cloud };
			s.slide = { slide && (a_r.loose || _pulse < 0.5f * kHardPulseSec), slide && a_r.loose };
			if (_cloud) {
				s.cloudSize = std::clamp(0.8f + a_r.kmh / 80.0f, 1.0f, 1.6f);  // bigger the faster: at 45 km/h they are out of sight after a moment
			}
			if (slide) {
				s.slideSize = std::clamp(0.8f + a_r.kmh / 60.0f, 0.8f, 1.3f);
			}
			return s;
		}

		// which side a point throws to this frame: +1 right, -1 left, the two of a pair never the same
		float Side(int a_point) const { return ((_draw >> 24) & 1u) == static_cast<std::uint32_t>(a_point & 1) ? 1.0f : -1.0f; }

	private:
		float         _hold{ 0.0f }, _pulse{ 0.0f };
		bool          _cloud{ false };
		std::uint32_t _draw{ 0x2545F491u };
	};

	// Which way a point throws, in the world: out to a side along the ground, a little up; the clouds a little forward (so they stay in sight longer), the slide's
	// back. By the ground, not by the bike: leaning, it would throw one side's into the ground.
	template <class V>
	V Direction(const V& a_right, const V& a_ground, float a_side, bool a_cloud)
	{
		const auto dot = [](const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
		const auto unit = [&](const V& a) { const float l = std::max(1e-6f, std::sqrt(dot(a, a))); return V{ a.x / l, a.y / l, a.z / l }; };
		const float d = dot(a_right, a_ground);
		const V     r = unit(V{ a_right.x - a_ground.x * d, a_right.y - a_ground.y * d, a_right.z - a_ground.z * d });
		const V     f{ a_ground.y * r.z - a_ground.z * r.y, a_ground.z * r.x - a_ground.x * r.z, a_ground.x * r.y - a_ground.y * r.x };
		const float ahead = a_cloud ? 0.35f : -0.25f, up = 0.30f;
		return unit(V{ r.x * a_side + f.x * ahead + a_ground.x * up, r.y * a_side + f.y * ahead + a_ground.y * up, r.z * a_side + f.z * ahead + a_ground.z * up });
	}

	// What it costs: frame times riding with the new dust in the air and without, and the fairer number, the second before it begins against the second after its
	// first one (the same place, nearly the same moment). Only for the log.
	class Cost
	{
	public:
		void Frame(float a_dt, bool a_on)
		{
			if (!(a_dt > 0.0f) || a_dt > 0.1f) {  // a load, a menu
				_run = 0.0f;
				_n = 0;
				_before = -1.0f;
				return;
			}
			_air = a_on ? 2.0f : std::max(0.0f, _air - a_dt);  // the puffs stay after the last is let out
			auto& g = _group[_air > 0.0f ? 1 : 0];
			g.sec += a_dt;
			++g.frames;
			if (a_on && !_was) {
				_before = _off >= 1.0f && _n > 0 ? Mean(1.0f) : -1.0f;
				_run = 0.0f;
				_after = 0.0f;
				_afterN = 0;
			}
			_off = a_on ? 0.0f : _off + a_dt;
			if (a_on && _before > 0.0f) {
				_run += a_dt;
				if (_run > 1.0f) {
					_after += a_dt;
					++_afterN;
				}
				if (_run >= 2.0f) {
					_diff += _after / _afterN - _before;
					++_pairs;
					_before = -1.0f;
				}
			} else if (!a_on) {
				_before = -1.0f;
			}
			_was = a_on;
			_ring[_at] = a_dt;
			_at = (_at + 1) % static_cast<int>(_ring.size());
			_n = std::min(_n + 1, static_cast<int>(_ring.size()));
		}

		int   Frames(bool a_with) const { return _group[a_with ? 1 : 0].frames; }
		float Ms(bool a_with) const { const auto& g = _group[a_with ? 1 : 0]; return g.frames ? 1000.0f * g.sec / g.frames : 0.0f; }
		int   Pairs() const { return _pairs; }
		float PairMs() const { return _pairs ? 1000.0f * _diff / _pairs : 0.0f; }

	private:
		struct Group { float sec{ 0.0f }; int frames{ 0 }; };

		float Mean(float a_sec) const  // of the last a_sec seconds
		{
			float t = 0.0f;
			int   n = 0;
			while (n < _n && t < a_sec) {
				t += _ring[(_at - 1 - n + 2 * static_cast<int>(_ring.size())) % static_cast<int>(_ring.size())];
				++n;
			}
			return n ? t / n : -1.0f;
		}

		Group                  _group[2];
		std::array<float, 256> _ring{};
		int                    _at{ 0 }, _n{ 0 }, _afterN{ 0 }, _pairs{ 0 };
		float                  _air{ 0.0f }, _off{ 0.0f }, _run{ 0.0f }, _before{ -1.0f }, _after{ 0.0f }, _diff{ 0.0f };
		bool                   _was{ false };
	};
}
