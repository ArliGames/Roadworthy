#include "MountMove.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace MountMove
{
	namespace
	{
		std::array<Move, kWays> moves;
		bool                    loaded = false;

		float Smooth(float a_from, float a_to, float a_t)
		{
			if (a_to <= a_from) {
				return a_t >= a_to ? 1.0f : 0.0f;
			}
			const float x = std::clamp((a_t - a_from) / (a_to - a_from), 0.0f, 1.0f);
			return x * x * (3.0f - 2.0f * x);
		}

		struct Reader
		{
			const std::vector<char>& data;
			std::size_t              at{ 0 };
			bool                     ok{ true };

			template <class T>
			T Next()
			{
				T v{};
				if (!ok || data.size() - at < sizeof(T)) {
					ok = false;
					return v;
				}
				std::memcpy(&v, data.data() + at, sizeof(T));
				at += sizeof(T);
				return v;
			}
			float Number(float a_most)  // a number that can be one of these, or the file isn't right
			{
				const float v = Next<float>();
				ok = ok && std::isfinite(v) && std::fabs(v) <= a_most;
				return v;
			}
		};

		// through b and c, from b to c, with a before and d after them
		float Cubic(float a, float b, float c, float d, float x)
		{
			return b + 0.5f * x * (c - a + x * (2.0f * a - 5.0f * b + 4.0f * c - d + x * (3.0f * (b - c) + d - a)));
		}

		constexpr int kLeg[2][3]{ { Rider::kLThigh, Rider::kLCalf, Rider::kLFoot }, { Rider::kRThigh, Rider::kRCalf, Rider::kRFoot } };
		constexpr int kArm[2][3]{ { Rider::kLUpper, Rider::kLFore1, Rider::kLHand }, { Rider::kRUpper, Rider::kRFore1, Rider::kRHand } };
		constexpr Vec3  kWristAtGrip{ 29.7f, 3.8f, 92.9f };       // build 234: her left wrist with the hand on its grip, in the bike's model (units) ...
		constexpr float kAtGrip = 3.0f, kOffGrip = 30.0f;         // ... so near she holds it, and so far away she doesn't yet

		constexpr Vec3 kToe[2]{ { 10.6619f, 0.0036f, -0.0007f }, { 10.6615f, 0.0f, 0.0f } };  // the toe joint against its foot (skeleton.nif)

		// her whole body as the movement has it at that moment, lifted by a_up units
		void Body(Rider::Skeleton& s, const Frame& f, const Rider::Xf& a_bike, float a_up)
		{
			using namespace Rider;
			for (int i = kCOM + 1; i < kBoneCount; ++i) {
				s.local[i].R = f.turn[i].ToMat3();
			}
			s.UpdateWorld(0);
			s.SetWorldRotation(kCOM, a_bike.R * f.turn[kCOM].ToMat3());
			// COM so that the hips are where the movement has them, as the riding pose does it
			s.SetWorldPosition(kCOM, a_bike.t + a_bike.R * (f.hips * a_bike.s) + a_bike.R.Col(2) * (a_bike.s * a_up) - (s.world[kPelvis].t - s.world[kCOM].t));
		}

		// her hands stay with the bike where the ground lifts or lowers her body, and (build 234) where the bike leans on its stand or its bars are turned
		float Hands(Rider::Skeleton& s, const Move& a_move, const Rider::Xf& a_bike, float a_up, float a_t, const Drawn* a_drawn)
		{
			float shortBy = 0.0f;
			for (int side = 0; side < 2; ++side) {
				const float holds = Smooth(a_move.hold[side] - 0.35f, a_move.hold[side], a_t);
				const float hand = -a_up * holds;
				if (a_drawn && holds > 0.0f) {
					const auto& wrist = s.world[kArm[side][2]];
					const Vec3  was = wrist.t, there = was - a_bike.R.Col(2) * (a_bike.s * a_up);  // as the movement has it at the bike
					const Vec3  at = a_bike.R.Transposed() * (there - a_bike.t) / a_bike.s;
					const Vec3  grip{ side == 0 ? kWristAtGrip.x : -kWristAtGrip.x, kWristAtGrip.y, kWristAtGrip.z };
					const float bars = 1.0f - Smooth(kAtGrip, kOffGrip, (at - grip).Length());  // near the grips it goes with the bars, elsewhere with the bike itself
					const Vec3  onBike = a_drawn->bike.t + a_drawn->bike.R * (at * a_drawn->bike.s);
					const Vec3  onBars = a_drawn->fork.t + a_drawn->fork.R * ((at - a_drawn->forkBase) * a_drawn->fork.s);
					const Vec3  to = was + (onBike + (onBars - onBike) * bars - was) * holds;
					const Mat3  back = a_bike.R.Transposed();
					const Quat  turn = VMath::Slerp(Quat{}, VMath::Slerp(Rider::ToQuat(a_drawn->bike.R * back), Rider::ToQuat(a_drawn->fork.R * back), bars), holds);
					if ((to - was).Length() > 0.01f || std::fabs(turn.w) < 0.9999999f) {
						const Mat3 turned = turn.ToMat3() * wrist.R;
						shortBy = std::max(shortBy, Rider::MoveEnd(s, kArm[side][0], kArm[side][1], kArm[side][2], to));
						s.SetWorldRotation(kArm[side][2], turned);
					}
				} else if (std::fabs(hand) > 0.01f) {
					shortBy = std::max(shortBy, Rider::MoveEnd(s, kArm[side][0], kArm[side][1], kArm[side][2], s.world[kArm[side][2]].t + a_bike.R.Col(2) * (a_bike.s * hand)));
				}
			}
			return shortBy;
		}
	}

	const char* Name(int a_way) { return a_way == kBack ? "from behind" : a_way == kLeft ? "from the left" : a_way == kRight ? "from the right" : a_way == kOffLeft ? "to the left" : a_way == kOffRight ? "to the right" : "?"; }

	const Move* Get(int a_way) { return loaded && a_way >= 0 && a_way < kWays ? &moves[a_way] : nullptr; }

	std::string Load(const std::string& a_file)
	{
		loaded = false;
		std::ifstream in(a_file, std::ios::binary);
		if (!in) {
			return "it isn't there";
		}
		const std::vector<char> data{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
		Reader                  r{ data };
		if (data.size() < 16 || std::memcmp(data.data(), "RWMV", 4) != 0) {
			return "it isn't a file of movements";
		}
		r.at = 4;
		if (r.Next<std::uint32_t>() != 2 || r.Next<std::uint32_t>() != kWays || r.Next<std::uint32_t>() != kMoveBones) {
			return "it is for another version";
		}
		std::array<Move, kWays> read;
		for (auto& m : read) {
			m.fps = r.Number(1000.0f);
			const auto frames = r.Next<std::uint32_t>();
			m.length = r.Number(20.0f);
			m.over = r.Number(20.0f);
			m.sits = r.Number(20.0f);
			m.hold[0] = r.Number(20.0f);
			m.hold[1] = r.Number(20.0f);
			m.rootX = r.Number(1000.0f);
			m.rootY = r.Number(1000.0f);
			const auto stands = r.Next<std::uint32_t>();
			if (!r.ok || frames < 2 || frames > 2000 || stands < 1 || stands > kMostStands || m.fps < 1.0f || m.over <= 0.0f || m.over >= m.length ||
				std::fabs(m.length - (frames - 1) / m.fps) > 0.01f) {
				return "its numbers can't be right";
			}
			for (std::uint32_t i = 0; i < stands; ++i) {
				Stand s;
				s.foot = r.Next<std::uint32_t>() ? 1 : 0;
				s.from = r.Number(20.0f);
				s.to = r.Number(20.0f);
				s.x = r.Number(1000.0f);
				s.y = r.Number(1000.0f);
				m.stands.push_back(s);
			}
			m.frames.resize(frames);
			for (auto& f : m.frames) {
				f.hips = { r.Number(1000.0f), r.Number(1000.0f), r.Number(1000.0f) };
				for (auto& q : f.turn) {
					q.w = r.Number(1.01f);
					q.x = r.Number(1.01f);
					q.y = r.Number(1.01f);
					q.z = r.Number(1.01f);
				}
			}
			if (!r.ok) {
				return "it is cut short, or a number in it can't be right";
			}
		}
		if (r.at != data.size()) {
			return "it is longer than it should be";
		}
		moves = std::move(read);
		loaded = true;
		return {};
	}

	Frame Move::At(float a_t) const
	{
		const int   last = static_cast<int>(frames.size()) - 1;
		const float at = std::clamp(a_t * fps, 0.0f, static_cast<float>(last));
		const int   k = std::min(static_cast<int>(at), last - 1);
		const float x = at - k;
		const auto& a = frames[std::max(k - 1, 0)];
		const auto& b = frames[k];
		const auto& c = frames[k + 1];
		const auto& d = frames[std::min(k + 2, last)];
		Frame       f;
		f.hips = { Cubic(a.hips.x, b.hips.x, c.hips.x, d.hips.x, x), Cubic(a.hips.y, b.hips.y, c.hips.y, d.hips.y, x), Cubic(a.hips.z, b.hips.z, c.hips.z, d.hips.z, x) };
		for (int i = 0; i < kMoveBones; ++i) {  // the file's turns never change sign from one picture to the next
			const auto &qa = a.turn[i], &qb = b.turn[i], &qc = c.turn[i], &qd = d.turn[i];
			f.turn[i] = Quat{ Cubic(qa.w, qb.w, qc.w, qd.w, x), Cubic(qa.x, qb.x, qc.x, qd.x, x), Cubic(qa.y, qb.y, qc.y, qd.y, x), Cubic(qa.z, qb.z, qc.z, qd.z, x) }.Normalized();
		}
		return f;
	}

	std::array<int, kOnWays> Order(float a_right, float a_ahead)
	{
		const float behind = -a_ahead - 0.45f;  // behind the seat
		const int   nearer = a_right <= 0.0f ? kLeft : kRight;
		const int   other = nearer == kLeft ? kRight : kLeft;
		if (std::fabs(a_right) < 0.7f * behind) {  // within 35 degrees of straight behind it
			return { kBack, nearer, other };
		}
		return { nearer, kBack, other };
	}

	// Her body goes with the ground under the foot that carries it, and with the lower one while both stand, so neither leg comes up short: down before the next foot
	// lands on lower ground, up once the last one has left it. From the last step it goes to the bike's own height until she sits. On higher ground it comes back down
	// to the bike as her hands do, or they wouldn't reach it: her knees bend more instead.
	float BodyUp(const Move& a_move, const Ground& a_ground, float a_t)
	{
		const auto& s = a_move.stands;
		const int   n = static_cast<int>(s.size());
		const float hands = std::max(Smooth(a_move.hold[0] - 0.35f, a_move.hold[0], a_t), Smooth(a_move.hold[1] - 0.35f, a_move.hold[1], a_t));
		const auto  ground = [&](int a_i) { return a_ground[a_i] > 0.0f ? a_ground[a_i] * (1.0f - hands) : a_ground[a_i]; };
		float       up = ground(0);
		for (int i = 1; i < n; ++i) {
			const bool lower = a_ground[i] < a_ground[i - 1];
			up += (ground(i) - up) * (lower ? Smooth(s[i].from - 0.2f, s[i].from, a_t) : Smooth(s[i - 1].to, s[i - 1].to + 0.2f, a_t));
		}
		return up * (1.0f - Smooth(std::min(s[n - 1].to, a_move.sits - 0.4f), a_move.sits, a_t));  // (getting off, the last of these feet stands there until the end)
	}

	// the ground's height while it stands; in the air between two steps with her body
	float FootUp(const Move& a_move, const Ground& a_ground, int a_foot, float a_t)
	{
		float up = 0.0f, to = -1.0f;
		for (int i = 0; i < static_cast<int>(a_move.stands.size()); ++i) {
			const auto& s = a_move.stands[i];
			if (s.foot != a_foot) {
				continue;
			}
			if (to < 0.0f) {
				up = a_ground[i];
			} else if (a_t > to) {
				up += (a_ground[i] - up) * Smooth(to, s.from, a_t);
				if (a_t < s.from) {
					const float air = std::sin((a_t - to) / (s.from - to) * 3.14159265f);
					up += (BodyUp(a_move, a_ground, a_t) - up) * air * air;
				}
			}
			to = s.to;
		}
		return to < 0.0f ? 0.0f : up * (1.0f - Smooth(to, a_move.sits, a_t));
	}

	float Over(const Move& a_move, float a_t) { return Smooth(a_move.over, a_move.length, a_t); }

	Posed Pose(Rider::Skeleton a_skel, const Move& a_move, const Ground& a_ground, float a_t, const Rider::Xf& a_bike, const std::array<Rider::Xf, Rider::kBoneCount>& a_riding, const Drawn* a_drawn)
	{
		using namespace Rider;
		auto&       s = a_skel;
		const Frame f = a_move.At(a_t);
		const float body = BodyUp(a_move, a_ground, a_t);
		const Vec3  up = a_bike.R.Col(2) * a_bike.s;
		Posed       out;

		Body(s, f, a_bike, body);
		// ground that isn't level with the wheels: the feet go with it, the hands stay with the bike
		for (int side = 0; side < 2; ++side) {
			const float foot = FootUp(a_move, a_ground, side, a_t) - body;
			if (std::fabs(foot) > 0.01f) {
				out.legShort = std::max(out.legShort, MoveEnd(s, kLeg[side][0], kLeg[side][1], kLeg[side][2], s.world[kLeg[side][2]].t + up * foot));
			}
		}
		out.armShort = Hands(s, a_move, a_bike, body, a_t, a_drawn);

		// and over into the riding pose
		const float over = Over(a_move, a_t);
		for (int i = 0; i < kBoneCount; ++i) {
			out.local[i] = s.local[i];
			if (over > 0.0f) {
				out.local[i].R = Slerp(ToQuat(s.local[i].R), ToQuat(a_riding[i].R), over).ToMat3();
				out.local[i].t = s.local[i].t + (a_riding[i].t - s.local[i].t) * over;
			}
		}
		for (int side = 0; side < 2; ++side) {
			out.toe[side] = f.turn[kBoneCount + side].ToMat3();
		}
		out.toeShare = 1.0f - over;
		return out;
	}

	Vec3 Ball(const Rider::Skeleton& a_skel, int a_side)
	{
		const auto& foot = a_skel.world[kLeg[a_side][2]];
		return foot.t + foot.R * (kToe[a_side] * foot.s);
	}

	// Build 181. The bike is upright under her here, whatever tilt it is drawn with: she and the ground are what counts, and the riding pose brings the tilt with it.
	// Her feet are held by the ball: while one stands, its ball stays on one spot on the ground, however her body, her size or the pose she goes over into move the
	// rest of the leg. That spot is where her foot is already (a_foot), or where the pose she ends in has it, so nothing slides at either end.
	Posed PoseOff(const Rider::Skeleton& a_skel, const Move& a_move, const Ground& a_ground, float a_t, const Rider::Xf& a_bike, const std::array<Rider::Xf, Rider::kBoneCount>& a_riding, const Standing& a_standing, const Vec3* a_foot, const Drawn* a_drawn)
	{
		using namespace Rider;
		const Vec3 up = a_bike.R.Col(2) * a_bike.s;
		const auto body = [&](float a_when) {
			Skeleton k = a_skel;
			Body(k, a_move.At(a_when), a_bike, BodyUp(a_move, a_ground, a_when));
			return k;
		};
		Skeleton stand = a_skel;
		stand.root = a_standing.root;
		stand.local = a_standing.local;
		stand.UpdateWorld(0);
		Skeleton ride = a_skel;
		ride.local = a_riding;
		ride.UpdateWorld(0);

		Skeleton    s = body(a_t);
		const Frame f = a_move.At(a_t);
		Posed       out;
		out.armShort = Hands(s, a_move, a_bike, BodyUp(a_move, a_ground, a_t), a_t, a_drawn);

		// where the ball of that foot stands in one of its steps
		const auto spot = [&](const Stand& a_step, int a_i) {
			Vec3 to{ a_step.x, a_step.y, 0.0f };
			Vec3 want = to;
			if (a_step.from <= 0.0f) {  // one of the two she ends on
				want = a_bike.R.Transposed() * (Ball(stand, a_step.foot) - a_bike.t) / a_bike.s;
			} else if (a_foot && a_step.to >= a_move.length) {
				want = *a_foot;
			}
			Vec3 off{ want.x - to.x, want.y - to.y, 0.0f };
			if (const float far = off.Length(); far > kFeetOff) {
				off = off * (kFeetOff / far);
			}
			to = to + off;
			to.z = a_ground[a_i];
			return a_bike.t + a_bike.R * (to * a_bike.s);
		};
		const auto ball = [&](int a_side) {
			const Stand *last = nullptr, *next = nullptr;
			Vec3         was, will;
			for (int i = 0; i < static_cast<int>(a_move.stands.size()); ++i) {
				const auto& step = a_move.stands[i];
				if (step.foot != a_side) {
					continue;
				}
				if (a_t >= step.from && a_t <= step.to) {
					return spot(step, i);
				}
				if (a_t > step.to) {
					last = &step;
					was = spot(step, i) - Ball(body(step.to), a_side);
				} else if (!next) {
					next = &step;
					will = spot(step, i) - Ball(body(step.from), a_side);
				}
			}
			// in the air: as the movement has it, and what it is off at the step before goes over into what it is off at the next one
			const float x = last ? Smooth(last->to, next ? next->from : a_move.sits, a_t) : 1.0f;
			return Ball(s, a_side) + was * (1.0f - x) + will * x;
		};

		const float standing = 1.0f - Smooth(0.0f, kStands, a_t);
		const float share = std::max(standing, Over(a_move, a_t));  // never both
		const auto& other = standing > 0.0f ? stand : ride;
		Vec3        at[2], own[2];  // own: the ankle as the movement alone has it
		Mat3        turned[2];
		for (int side = 0; side < 2; ++side) {
			const int foot = kLeg[side][2];
			at[side] = ball(side);
			own[side] = at[side] - s.world[foot].R * (kToe[side] * s.world[foot].s);
			at[side] = at[side] + (Ball(other, side) - at[side]) * share;
			turned[side] = Slerp(ToQuat(s.world[foot].R), ToQuat(other.world[foot].R), share).ToMat3();
		}
		const Vec3 com = s.world[kCOM].t + (other.world[kCOM].t - s.world[kCOM].t) * share;
		const Mat3 comTurned = Slerp(ToQuat(s.world[kCOM].R), ToQuat(other.world[kCOM].R), share).ToMat3();
		for (int i = kCOM + 1; i < kBoneCount; ++i) {
			s.local[i].R = share >= 1.0f ? other.local[i].R : Slerp(ToQuat(s.local[i].R), ToQuat(other.local[i].R), share).ToMat3();
			s.local[i].t = s.local[i].t + (other.local[i].t - s.local[i].t) * share;
		}
		s.UpdateWorld(0);
		s.SetWorldRotation(kCOM, comTurned);
		s.SetWorldPosition(kCOM, com);
		if (share < 1.0f) {
			// where the ground is so low that the leg she stands on is too short for it, she comes down to it a little, her hands staying where they are
			float drop = 0.0f;
			for (int side = 0; side < 2; ++side) {
				const bool stands = std::ranges::any_of(a_move.stands, [&](const Stand& a_step) { return a_step.foot == side && a_t >= a_step.from && a_t <= a_step.to; });
				const Vec3 ankle = a_foot ? at[side] - turned[side] * (kToe[side] * s.world[kLeg[side][2]].s) : own[side];  // (coming from its peg: where it is going)
				const Vec3 hip = s.world[kLeg[side][0]].t;
				const float leg = 0.99f * ((s.world[kLeg[side][1]].t - hip).Length() + (s.world[kLeg[side][2]].t - s.world[kLeg[side][1]].t).Length());
				if (!stands) {
					continue;
				}
				const Vec3  n = a_bike.R.Col(2);
				const float high = VMath::Dot(hip - ankle, n);
				const float aside = (hip - ankle - n * high).Length();
				const float over = high - std::sqrt(std::max(leg * leg - aside * aside, 0.0f));  // units
				const float soft = 1.5f * (1.0f - share);                                        // it begins gently, just before the leg is straight
				drop = std::max(drop, over >= soft ? over : over <= -soft ? 0.0f : (over + soft) * (over + soft) / (4.0f * soft));
			}
			drop = std::min(drop, kDrop) * (a_foot ? 1.0f : 1.0f - share);
			if (drop > 0.01f) {
				const Vec3 hand[2]{ s.world[kArm[0][2]].t, s.world[kArm[1][2]].t };
				s.SetWorldPosition(kCOM, com - up * drop);
				for (int side = 0; side < 2; ++side) {
					const float stays = Smooth(a_move.hold[side] - 0.35f, a_move.hold[side], a_t);
					out.armShort = std::max(out.armShort, MoveEnd(s, kArm[side][0], kArm[side][1], kArm[side][2], hand[side] - up * (drop * (1.0f - stays))));
				}
			}
			for (int side = 0; side < 2; ++side) {
				const int foot = kLeg[side][2];
				out.legShort = std::max(out.legShort, MoveEnd(s, kLeg[side][0], kLeg[side][1], foot, at[side] - turned[side] * (kToe[side] * s.world[foot].s)));
				s.SetWorldRotation(foot, turned[side]);
			}
		}
		out.local = s.local;
		for (int side = 0; side < 2; ++side) {
			out.toe[side] = f.turn[kBoneCount + side].ToMat3();
		}
		out.toeShare = 1.0f - share;
		return out;
	}
}
