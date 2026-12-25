#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Build 189: the flame out of the nozzle at the tail's end (Arli's idea, 2026-12-24: "This bike is fusion powered, so we can probably do something more
// fun than normal exhaust pops ... a circular blue-ish flame jet ... Not like it's supposed to be propelled by it ... Or possibly at high speeds there
// could be a very low steady flame out of it"). One rule for all of it: it follows how hard the engine turns.
// - A pop, or two or three, when the throttle is let go after a hard pull. Not every time.
// - A low steady flame close to top speed with the throttle open, and nowhere else.
// - A burnout (build 189d; up to 189c it had the low flame, unsteady; Arli: it "shouldn't be constant"): a small pop now and then while the tyre
//   spins; two or three, the big one first, as the bike takes off from it; one to three when the throttle is let go of instead. These every time.
// Nothing else comes of it: it doesn't push the bike and burns nobody. The settings tape switches it off ("Exhaust Flame").
// What is seen are flat pieces in the mesh (tools\flame\add_flame.py), ten drawn moments, one of them shown at a time and turned at random every few
// hundredths of a second, as the game's own fires go through their drawn moments; Driver.cpp, UpdateFlame. Since build 189b it comes from inside the nozzle,
// which is opened up for it, and fits exactly between its wall and the plug in its middle: the pieces are never made smaller or bigger, there are longer
// and shorter ones instead (build 189 had five and changed their size).
// Numbers only, no game headers: tools\simtest\flame.cpp tests it with the real physics.
namespace Flame
{
	enum Shape : int
	{
		kNone = -1,
		kPop,       // a pop at its fullest: the first of a row, and a smaller one
		kPopSmall,
		kOut,       // the same two going out, orange
		kOutSmall,
		kLow1,      // the low flame, from hardly there to all there
		kLow6 = kLow1 + 5,
		kShapes
	};
	inline constexpr const char* kNode = "MC_Flame";            // on the nozzle's floor; the pieces hang on it
	inline constexpr const char* kLightNode = "MC_FlameLight";  // a little behind it: its light
	inline constexpr const char* kPieces[kShapes]{ "Pop1", "Pop2", "Out1", "Out2", "Low1", "Low2", "Low3", "Low4", "Low5", "Low6" };  // after MC_Flame and the colour (FlameColors.h)

	// How fast that is on the game's roads, with their turns and bumps (Arli's rides, 1300 s with the throttle open, builds 170 to 189): half of the time under 40 km/h, a quarter over 48, a tenth over 54.
	// Flat out on an even, straight road it is 67 (worked out with the physics, [Physics] MaxSpeedKmh 70), which build 189 went by: hardly a flame but in burnouts
	inline constexpr float kPullKmh = 30.0f;   // a pull that ends in pops got at least this fast (build 189: 45, 189b: 35)
	inline constexpr float kPullSec = 1.0f;    // and had the throttle open for this long (up to 189b: 1.2)
	inline constexpr float kLowKmh = 44.0f;    // from here on the low flame can come, faint (build 189: 57, all there at 66; 189b: 47 and 56)
	inline constexpr float kFullKmh = 53.0f;   // here it is all there
	inline constexpr float kStayKmh = 6.0f;    // and it stays until the bike is this much slower than kLowKmh: a turn, a bump
	inline constexpr float kLowAfterSec = 0.6f;  // so fast for this long first (up to 189b: 1)
	inline constexpr float kRestSec = 4.0f;    // between two times of popping (up to 189b: 6)
	inline constexpr float kBurnSec = 1.0f;     // a burnout this long ends in pops; shorter ones, a tap of the throttle, don't
	inline constexpr float kStrainFirst[]{ 1.2f, 2.2f }, kStrainNext[]{ 1.5f, 3.0f };  // s to its first small pop, and between them: from, to
	// Build 193, in the Modify screen's list of colours: a pop at each one she comes to, then its low flame, growing in out of it, until she goes on or leaves
	inline constexpr float kLookAfterSec = 0.1f, kLookRate = 3.0f;  // s after the pop began (it is seen for 0.13, so nothing goes dark in between), and how much of it more each second
	inline constexpr float kStrength[]{ 1.0f, 0.85f, 0.7f };  // the light of the first, second and third pop
	inline constexpr int   kQuieter[]{ 0, 200, 500 };         // and how much quieter (hundredths of a dB)
	// The spinning tyre squeals 9 dB over the engine of a moment after letting go, which the pops' loudness was made for and Arli found right: those of
	// a burnout and of taking off from it are this much louder, or they would drown (worked out from the files, build 189d)
	inline constexpr int   kBurnLouder = 500;

	// The sounds (Arli's choice of 2026-12-24, "6 and B", TEST.md build 189), records of ours with the game's own files. How much each is turned down, in
	// hundredths of a dB, worked out from the files (tools\sound\flame_levels.py): a pop 11 dB(A) over the engine with the throttle closed, the bang in it
	// 2 less than the jet; the low flame was 5 under the engine flat out and far less while faint, since build 189c (Arli: drowned out) 4.5 louder and fading less as it gets faint; all that with [Sound] Attenuation 400, and as much more or less as that is.
	inline constexpr std::uint32_t kLowSound = 0x837, kJetSound = 0x838, kBangSound = 0x839;  // and 83A, 83B
	inline constexpr int           kLowDown = 540, kJetDown = 890, kBangDown[]{ 385, 840, 675 }, kEngineDown = 400, kSilent = 10000;
	inline constexpr float         kJetSpeed = 0.9f, kJetSec = 0.06f, kBangSec = 0.04f;       // only their first moment is heard ...
	inline constexpr std::uint16_t kJetFadeMs = 200, kBangFadeMs = 160, kLowFadeMs = 120;     // ... then they fade out
	// the light, a plain one without shadows: the flash of the Gauss gun super mutants carry, 0022E05C FXGaussSupMuzFlashLight, reaching 200 units (2.9 m)
	inline constexpr std::uint32_t kLight = 0x0022E05C;
	inline constexpr float         kBright = 1.8f;      // a pop's; the rest is a share of it (Picture::light)
	inline constexpr float         kLightSec = 3.0f;    // dark this long, the light is given back

	// how much the low flame is turned down
	inline int LowDown(float a_low) { return a_low <= 0.02f ? kSilent : std::min(kSilent, kLowDown + static_cast<int>(-1200.0f * std::log10(std::min(a_low, 1.0f)))); }

	using Draw = float (*)();  // a random number from 0 to 1

	struct Engine
	{
		bool  on{ false };  // it runs, she rides, no water in it
		float throttle{ 0.0f };
		float kmh{ 0.0f };  // as fast as with MaxSpeedKmh 70
		float burnout{ 0.0f };  // brake and throttle together: 1 = at a standstill, less = still rolling, the tyre spinning more and more (build 190)
	};

	class Burner
	{
	public:
		enum Why { kLetGo, kLaunch, kBurnLetGo };

		float low{ 0.0f };     // the low flame, 0 to 1
		int   popped{ -1 };    // a pop begins now: how far down its row (0 to 2, each smaller); -1 = none
		bool  first{ false };  // it is the first of a row
		int   quieter{ 0 };    // its sound, hundredths of a dB; below 0 = louder
		int   row{ 0 };        // how many the last row had
		Why   why{ kLetGo };   // and what it came of
		bool  none{ false };   // let go of now after such a pull, but this time nothing comes
		float pull{ 0.0f };    // s the throttle has been open
		float burn{ 0.0f };    // s of this burnout, or of the one the last row came of
		int   strained{ 0 };   // its small pops

		void Step(const Engine& a_e, float a_dt, Draw a_draw)
		{
			popped = -1;
			first = none = false;
			_looked = -1;
			if (!a_e.on) {
				*this = {};
				return;
			}
			_rest += a_dt;
			const bool open = a_e.throttle >= 0.7f;
			_since = open ? 0.0f : _since + a_dt;
			const bool letGo = a_e.throttle <= 0.2f && _since <= 0.4f;  // within 0.4 s from open to nearly closed

			const bool held = a_e.burnout >= (_burning ? 0.01f : 0.5f);  // from halfway on, until the brake is let go
			if (held) {
				Burnout(open, letGo, a_dt, a_draw);
			} else if (_burning) {
				_burning = false;
				if (burn >= kBurnSec && open) {  // the brake let go with the throttle open: it takes off
					Row(kLaunch, a_draw() < 0.5f ? 2 : 3, 0.02f);
				} else if (burn >= kBurnSec && letGo) {  // both at once
					Row(kBurnLetGo, Some(a_draw), 0.03f);
				}
				pull = 0.0f;
			}

			// the pull, and letting go of it
			if (open) {
				pull = std::min(pull + a_dt, 10.0f);
				_fast = !held && a_e.kmh >= kPullKmh;
			} else {
				if (letGo && _fast && pull >= kPullSec) {
					LetGo(a_draw);
				}
				if (a_e.throttle <= 0.2f || _since > 0.4f) {
					pull = 0.0f;
				}
			}
			if (_left > 0) {
				if (why != kLaunch && a_e.throttle > 0.4f) {
					_left = 0;  // on the throttle again: no more of them
				} else if ((_wait -= a_dt) <= 0.0f) {
					popped = row - _left--;
					first = popped == 0;
					quieter = kQuieter[std::clamp(popped, 0, 2)] - (why == kLaunch ? kBurnLouder : 0);
					_wait = why == kLaunch ? 0.12f + 0.08f * a_draw() : 0.15f + 0.15f * a_draw();
				}
			}

			// the low flame
			const bool there = a_e.throttle >= 0.6f && !held && a_e.kmh >= kLowKmh - (low > 0.0f ? kStayKmh : 0.0f);
			_there = there ? std::min(_there + a_dt, kLowAfterSec) : std::max(0.0f, _there - 2.0f * a_dt);
			float want = 0.0f;
			if (there && (_there >= kLowAfterSec || low > 0.0f)) {
				want = 0.35f + 0.65f * std::clamp((a_e.kmh - kLowKmh) / (kFullKmh - kLowKmh), 0.0f, 1.0f);
			}
			// grows in slowly, fades as the revs drop, out at once with the throttle closed
			const float rate = want > low ? 0.8f : a_e.throttle < 0.3f ? 8.0f : 2.0f;
			low += std::clamp(want - low, -rate * a_dt, rate * a_dt);
		}

		// build 193: instead of Step while a colour is looked at in the list; the bike stands, its engine is off
		void Look(int a_color, float a_dt)
		{
			if (a_color != _looked) {
				*this = {};
				_looked = a_color;
				popped = 0;
				return;
			}
			popped = -1;
			if ((_there += a_dt) >= kLookAfterSec) {
				low = std::min(1.0f, low + kLookRate * a_dt);
			}
		}

	private:
		// brake and throttle held, the tyre spinning
		void Burnout(bool a_open, bool a_letGo, float a_dt, Draw a_draw)
		{
			const auto between = [&](const float (&a_s)[2]) { return a_s[0] + (a_s[1] - a_s[0]) * a_draw(); };
			if (a_open && !_burning) {
				_burning = true;
				burn = 0.0f;
				strained = 0;
				_strain = between(kStrainFirst);
			}
			if (!_burning) {
				return;
			}
			if (a_letGo) {
				_burning = false;
				if (burn >= kBurnSec) {
					Row(kBurnLetGo, Some(a_draw), 0.03f);
				}
			} else if (!a_open) {
				_burning = _since <= 0.4f;  // the throttle eased off: over, without any
			} else if (burn += a_dt; (_strain -= a_dt) <= 0.0f) {
				_strain = between(kStrainNext);
				++strained;
				popped = 2;  // a small one
				quieter = kQuieter[1] - kBurnLouder;
			}
		}

		static int Some(Draw a_draw)
		{
			const float d = a_draw();
			return d < 0.35f ? 1 : d < 0.75f ? 2 : 3;
		}

		void Row(Why a_why, int a_pops, float a_wait)
		{
			why = a_why;
			row = _left = a_pops;
			_wait = a_wait;
			_rest = 0.0f;
		}

		void LetGo(Draw a_draw)
		{
			pull = 0.0f;
			if (_rest < kRestSec) {
				return;
			}
			if (a_draw() > (_missed ? 0.95f : 0.75f)) {  // not every time, but seldom twice nothing
				_missed = none = true;
				return;
			}
			_missed = false;
			const int pops = Some(a_draw);
			Row(kLetGo, pops, 0.03f + 0.06f * a_draw());
		}

		float _since{ 0.0f };  // s since the throttle was open
		bool  _fast{ false };  // the pull got fast enough
		float _rest{ kRestSec };
		bool  _missed{ false };
		int   _left{ 0 };      // pops still to come
		float _wait{ 0.0f };   // s until the next one
		float _there{ 0.0f };  // s close to top speed
		bool  _burning{ false };  // in a burnout with the throttle open
		float _strain{ 0.0f };    // s until its next small pop
		int   _looked{ -1 };      // the colour looked at in the list (build 193)
	};

	// what is shown of it in this frame
	class Picture
	{
	public:
		static constexpr float kPopSec = 0.055f;   // a pop at its fullest
		static constexpr float kOutSec = 0.075f;   // and going out
		static constexpr float kTurnSec = 0.04f;   // each moment of the low flame

		int   shape{ kNone };
		float turn{ 0.0f };   // about the nozzle's middle, rad
		float light{ 0.0f };  // 0 to 1
		bool  orange{ false };

		void Step(const Burner& a_b, float a_dt, Draw a_draw)
		{
			if (a_b.popped >= 0) {
				_strength = kStrength[std::clamp(a_b.popped, 0, 2)];
				_age = 0.0f;
				_moment = 0;
				_small = a_b.popped > 0;
				Show(_small ? kPopSmall : kPop, a_draw, _strength, false);
				return;
			}
			if (_age >= 0.0f) {
				_age += a_dt;
				if (_age < kPopSec) {
					return;  // as it is
				}
				if (_moment == 0) {  // seen at least once, however long the frame was
					_moment = 1;
					_age = kPopSec;
					Show(_small ? kOutSmall : kOut, a_draw, 0.45f * _strength, true);
					return;
				}
				if (_age < kPopSec + kOutSec) {
					return;
				}
				_age = -1.0f;
				_turnIn = 0.0f;
			}
			if (a_b.low <= 0.02f) {
				shape = kNone;
				light = 0.0f;
				_turnIn = 0.0f;
				return;
			}
			if ((_turnIn -= a_dt) > 0.0f && shape >= kLow1) {
				return;
			}
			_turnIn = kTurnSec * (0.75f + 0.5f * a_draw());
			// as long as it is strong, a little longer or shorter each time; never the same twice in a row
			const float at = std::clamp(5.0f * a_b.low + 0.9f * (2.0f * a_draw() - 1.0f), 0.0f, 5.0f);
			int         next = kLow1 + static_cast<int>(at + 0.5f);
			if (next == shape) {
				next += next == kLow1 || (next < kLow6 && static_cast<float>(kLow1) + at > static_cast<float>(next)) ? 1 : -1;
			}
			Show(next, a_draw, 0.16f * (0.2f * static_cast<float>(next - kLow1 + 1) - 0.1f), false);
		}

	private:
		void Show(int a_shape, Draw a_draw, float a_light, bool a_orange)
		{
			shape = a_shape;
			turn = 6.2831853f * a_draw();
			light = a_light;
			orange = a_orange;
		}

		float _age{ -1.0f };  // s since the pop began; below 0 = there is none
		int   _moment{ 0 };
		float _strength{ 1.0f };
		bool  _small{ false };
		float _turnIn{ 0.0f };
	};
}
