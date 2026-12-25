#include "RiderPose.h"

#include "FootDown.h"
#include "GripPose.inc"

#include <algorithm>
#include <cmath>

namespace Rider
{
	namespace
	{
		constexpr float kDeg = 0.017453293f;
		const Vec3      kWorldUp{ 0.0f, 0.0f, 1.0f };

		struct BoneDef
		{
			const char* name;
			int         parent;
		};

		constexpr BoneDef kBones[kBoneCount] = {
			{ "COM", -1 },
			{ "Pelvis", kCOM },
			{ "LLeg_Thigh", kPelvis },
			{ "LLeg_Calf", kLThigh },
			{ "LLeg_Foot", kLCalf },
			{ "RLeg_Thigh", kPelvis },
			{ "RLeg_Calf", kRThigh },
			{ "RLeg_Foot", kRCalf },
			{ "SPINE1", kCOM },
			{ "SPINE2", kSpine1 },
			{ "Chest", kSpine2 },
			{ "Neck", kChest },
			{ "HEAD", kNeck },
			{ "LArm_Collarbone", kChest },
			{ "LArm_UpperArm", kLCollar },
			{ "LArm_ForeArm1", kLUpper },
			{ "LArm_ForeArm2", kLFore1 },
			{ "LArm_ForeArm3", kLFore2 },
			{ "LArm_Hand", kLFore3 },
			{ "RArm_Collarbone", kChest },
			{ "RArm_UpperArm", kRCollar },
			{ "RArm_ForeArm1", kRUpper },
			{ "RArm_ForeArm2", kRFore1 },
			{ "RArm_ForeArm3", kRFore2 },
			{ "RArm_Hand", kRFore3 },
			{ "LArm_UpperTwist1", kLUpper },
			{ "LArm_UpperTwist2", kLTwist1 },
			{ "RArm_UpperTwist1", kRUpper },
			{ "RArm_UpperTwist2", kRTwist1 },
			{ "LArm_Finger11", kLHand },
			{ "LArm_Finger12", kLF11 },
			{ "LArm_Finger13", kLF12 },
			{ "LArm_Finger21", kLHand },
			{ "LArm_Finger22", kLF21 },
			{ "LArm_Finger23", kLF22 },
			{ "LArm_Finger31", kLHand },
			{ "LArm_Finger32", kLF31 },
			{ "LArm_Finger33", kLF32 },
			{ "LArm_Finger41", kLHand },
			{ "LArm_Finger42", kLF41 },
			{ "LArm_Finger43", kLF42 },
			{ "LArm_Finger51", kLHand },
			{ "LArm_Finger52", kLF51 },
			{ "LArm_Finger53", kLF52 },
			{ "RArm_Finger11", kRHand },
			{ "RArm_Finger12", kRF11 },
			{ "RArm_Finger13", kRF12 },
			{ "RArm_Finger21", kRHand },
			{ "RArm_Finger22", kRF21 },
			{ "RArm_Finger23", kRF22 },
			{ "RArm_Finger31", kRHand },
			{ "RArm_Finger32", kRF31 },
			{ "RArm_Finger33", kRF32 },
			{ "RArm_Finger41", kRHand },
			{ "RArm_Finger42", kRF41 },
			{ "RArm_Finger43", kRF42 },
			{ "RArm_Finger51", kRHand },
			{ "RArm_Finger52", kRF51 },
			{ "RArm_Finger53", kRF52 },
		};

		Mat3 FromCols(const Vec3& a, const Vec3& b, const Vec3& c)
		{
			Mat3 m;
			m.m[0][0] = a.x; m.m[1][0] = a.y; m.m[2][0] = a.z;
			m.m[0][1] = b.x; m.m[1][1] = b.y; m.m[2][1] = b.z;
			m.m[0][2] = c.x; m.m[1][2] = c.y; m.m[2][2] = c.z;
			return m;
		}

		Vec3 AnyPerpendicular(const Vec3& a_v)
		{
			const Vec3 o = std::fabs(a_v.x) < 0.9f ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 };
			return VMath::Cross(a_v, o).Normalized();
		}

		// axis (unit) and angle of a rotation
		void AxisAngleOf(const Mat3& a_R, Vec3& a_axis, float& a_angle)
		{
			Quat q = ToQuat(a_R);
			if (q.w < 0) {
				q = { -q.w, -q.x, -q.y, -q.z };
			}
			const float s = std::sqrt(std::max(0.0f, 1.0f - q.w * q.w));
			a_angle = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
			a_axis = s > 1e-5f ? Vec3{ q.x / s, q.y / s, q.z / s } : Vec3{ 0, 0, 1 };
		}

		// how far a rotation turns about the bone's own length (+X), radians
		float RollOf(const Mat3& a_R)
		{
			const Quat  q = ToQuat(a_R);
			const float a = 2.0f * std::atan2(q.x, q.w);
			return a > 3.14159265f ? a - 6.2831853f : (a < -3.14159265f ? a + 6.2831853f : a);
		}

		Mat3 RollX(float a_rad) { return Quat::AxisAngle({ 1, 0, 0 }, a_rad).ToMat3(); }

		// two-bone IK: a (upper) -> b (middle) -> c (end), all bone indices; end goes to a_target, the joint
		// bends towards a_pole. Keeps the animation's hinge plane orientation relative to each bone (no twisting).
		float TwoBone(Skeleton& s, int a, int b, int c, const Vec3& a_target, const Vec3& a_pole, float a_reach)
		{
			const Vec3  A = s.world[a].t;
			const Vec3  B = s.world[b].t;
			const Vec3  C = s.world[c].t;
			const float l1 = (B - A).Length();
			const float l2 = (C - B).Length();
			if (l1 < 1e-3f || l2 < 1e-3f) {
				return 0.0f;
			}
			Vec3        d = a_target - A;
			const float want = d.Length();
			const float D = std::clamp(want, std::fabs(l1 - l2) + 0.01f, (l1 + l2) * a_reach);
			const Vec3  dir = want > 1e-4f ? d / want : AnyPerpendicular(B - A);
			const float cosA = std::clamp((l1 * l1 + D * D - l2 * l2) / (2.0f * l1 * D), -1.0f, 1.0f);
			const float sinA = std::sqrt(1.0f - cosA * cosA);
			Vec3        perp = (a_pole - A) - dir * VMath::Dot(a_pole - A, dir);
			perp = perp.Length() > 1e-4f ? perp.Normalized() : AnyPerpendicular(dir);
			const Vec3 knee = A + dir * (l1 * cosA) + perp * (l1 * sinA);
			const Vec3 end = A + dir * D;

			// upper bone: map the current (bone direction, bend plane normal) onto the new ones
			const Vec3 u0 = (B - A) / l1;
			const Vec3 n0raw = VMath::Cross(B - A, C - B);
			const Vec3 u1 = (knee - A).Normalized();
			Vec3       n1 = VMath::Cross(knee - A, end - knee);
			Mat3       Q;
			if (n0raw.Length() > 0.03f * l1 * l2 && n1.Length() > 1e-4f) {
				const Vec3 n0 = n0raw.Normalized();
				n1 = n1.Normalized();
				const Mat3 F0 = FromCols(u0, n0, VMath::Cross(u0, n0));
				const Mat3 F1 = FromCols(u1, n1, VMath::Cross(u1, n1));
				Q = F1 * F0.Transposed();
			} else {
				Q = RotationFromTo(u0, u1);
			}
			s.RotateWorld(a, Q);

			// middle bone: swing its end onto the target
			const Vec3 B2 = s.world[b].t;
			const Vec3 C2 = s.world[c].t;
			s.RotateWorld(b, RotationFromTo(C2 - B2, end - B2));
			return std::max(0.0f, want - D);
		}
	}

	const char* BoneName(int a_bone) { return kBones[a_bone].name; }
	int         DefaultParent(int a_bone) { return kBones[a_bone].parent; }

	Mat3 RotationFromTo(const Vec3& a_from, const Vec3& a_to)
	{
		const Vec3  a = a_from.Normalized();
		const Vec3  b = a_to.Normalized();
		const float c = VMath::Dot(a, b);
		if (c > 0.999999f) {
			return Mat3{};
		}
		if (c < -0.999999f) {
			return Quat::AxisAngle(AnyPerpendicular(a), 3.14159265f).ToMat3();
		}
		const Vec3 axis = VMath::Cross(a, b);
		return Quat::AxisAngle(axis, std::atan2(axis.Length(), c)).ToMat3();
	}

	Quat ToQuat(const Mat3& R)
	{
		const auto& m = R.m;
		const float tr = m[0][0] + m[1][1] + m[2][2];
		Quat        q;
		if (tr > 0) {
			const float s = std::sqrt(tr + 1.0f) * 2;
			q = { 0.25f * s, (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s };
		} else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
			const float s = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2;
			q = { (m[2][1] - m[1][2]) / s, 0.25f * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s };
		} else if (m[1][1] > m[2][2]) {
			const float s = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2;
			q = { (m[0][2] - m[2][0]) / s, (m[0][1] + m[1][0]) / s, 0.25f * s, (m[1][2] + m[2][1]) / s };
		} else {
			const float s = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2;
			q = { (m[1][0] - m[0][1]) / s, (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25f * s };
		}
		return q.Normalized();
	}

	Mat3 Orthonormalized(const Mat3& a_R)
	{
		const Vec3 x = a_R.Col(0).Normalized();
		Vec3       y = a_R.Col(1);
		y = (y - x * VMath::Dot(x, y)).Normalized();
		return FromCols(x, y, VMath::Cross(x, y));
	}

	float MoveEnd(Skeleton& a_skel, int a_upper, int a_middle, int a_end, const Vec3& a_to)
	{
		const Vec3  A = a_skel.world[a_upper].t;
		const Vec3  B = a_skel.world[a_middle].t;
		const Vec3  d = (a_skel.world[a_end].t - A).Normalized();
		const Vec3  bend = (B - A) - d * VMath::Dot(B - A, d);
		const Mat3  turned = a_skel.world[a_end].R;
		const float off = TwoBone(a_skel, a_upper, a_middle, a_end, a_to, B + bend * 10.0f, 0.998f);
		a_skel.SetWorldRotation(a_end, turned);
		return off;
	}

	bool Skeleton::IsDescendant(int a_bone, int a_of) const
	{
		for (int p = parent[a_bone]; p >= 0; p = parent[p]) {
			if (p == a_of) {
				return true;
			}
		}
		return false;
	}

	void Skeleton::UpdateWorld(int a_from)
	{
		// bones are ordered parents first: recomputing everything from a_from on is correct (and cheap)
		for (int i = a_from; i < kBoneCount; ++i) {
			const Xf& P = parent[i] < 0 ? root : world[parent[i]];
			const Xf& L = local[i];
			world[i].R = P.R * L.R;
			world[i].t = P.t + P.R * (L.t * P.s);
			world[i].s = P.s * L.s;
		}
	}

	void Skeleton::SetWorldRotation(int a_bone, const Mat3& a_R)
	{
		const Xf& P = parent[a_bone] < 0 ? root : world[parent[a_bone]];
		local[a_bone].R = Orthonormalized(P.R.Transposed() * a_R);
		UpdateWorld(a_bone);
	}

	void Skeleton::SetWorldPosition(int a_bone, const Vec3& a_t)
	{
		const Xf& P = parent[a_bone] < 0 ? root : world[parent[a_bone]];
		local[a_bone].t = P.R.Transposed() * (a_t - P.t) / (P.s != 0.0f ? P.s : 1.0f);
		UpdateWorld(a_bone);
	}

	static Result SolveWith(Skeleton s, const Targets& t, const Params& p, float a_along)
	{
		Result r;
		// 0. her hips tilted back (Params::hipsBackDeg): COM's parent is her own frame (X right, Y forward, Z up), so + about X takes her
		//    upper body back. Before anything is measured, as when the game's animation did it: her head keeps its level from here (step 3).
		if (p.hipsBackDeg != 0.0f) {
			s.local[kCOM].R = Quat::AxisAngle({ 1, 0, 0 }, p.hipsBackDeg * kDeg).ToMat3() * s.local[kCOM].R;
		}
		const auto rest = s.local;  // the arms' rolls are measured from here (the rest pose, PoseFromRestPose)
		s.UpdateWorld(0);

		const Vec3 right = t.bike.Col(0).Normalized();
		const Vec3 fwd = t.bike.Col(1).Normalized();
		const Vec3 up = t.bike.Col(2).Normalized();

		// the handlebars' angle about the steering head, + = left
		float bars = 0.0f;
		{
			Vec3 ax;
			AxisAngleOf(t.barTurn, ax, bars);
			bars *= VMath::Dot(ax, up) < 0.0f ? -1.0f : 1.0f;
		}
		const auto& st = p.steer;
		const int   outer = bars > 0.0f ? 1 : 0;

		// 1. the whole body turns with the bike (heading, lean, pitch); the pelvis sits on the seat
		const Mat3 rootR = Orthonormalized(s.root.R);
		// the head's own "up" (bone +X) in the animation, turned only by the heading difference: kept level later
		Vec3 headUp0 = s.world[kHead].R.Col(0);
		{
			Vec3 rf = rootR.Col(1);
			Vec3 bf = fwd;
			rf.z = 0.0f;
			bf.z = 0.0f;
			if (rf.Length() > 1e-3f && bf.Length() > 1e-3f) {
				headUp0 = RotationFromTo(rf, bf) * headUp0;
			}
		}
		s.RotateWorld(kCOM, t.bike * rootR.Transposed());
		const float hipsOver = FootDown::kHipsOver * (std::clamp(t.footDown[1], 0.0f, 1.0f) - std::clamp(t.footDown[0], 0.0f, 1.0f));  // build 160
		s.SetWorldPosition(kCOM, t.pelvis + up * t.pelvisLift + right * (st.hipsOut * bars / kDeg + hipsOver) - (s.world[kPelvis].t - s.world[kCOM].t));
		const Mat3 footR[2] = { s.world[kLFoot].R, s.world[kRFoot].R };

		// 2. upper body: take back a share of the bike's lean/pitch, then lean towards the bars,
		//    spread over the three spine bones
		Vec3 torsoUp = t.torsoUp;
		if (torsoUp.Length() < 0.5f) {
			torsoUp = up + (kWorldUp - up) * p.upright;
		}
		if (a_along > 0.0f) {  // build 205, see Solve
			torsoUp = torsoUp.Normalized() * (1.0f - a_along) + up * a_along;
		}
		const Mat3 U = RotationFromTo(up, torsoUp.Normalized());
		Vec3       rightH = right - kWorldUp * VMath::Dot(right, kWorldUp);
		rightH = rightH.Length() > 1e-3f ? rightH.Normalized() : right;
		const Mat3 L = Quat::AxisAngle(rightH, -(p.leanForwardDeg + t.extraLeanDeg) * kDeg).ToMat3();
		Vec3       eAxis;
		float      eAngle;
		AxisAngleOf(L * U, eAxis, eAngle);
		const Mat3 part = Quat::AxisAngle(eAxis, eAngle / 3.0f).ToMat3();
		for (int b : { kSpine1, kSpine2, kChest }) {
			s.RotateWorld(b, part);
		}

		// 2b. following the handlebars: the chest turns with them, tilts into the turn and leans forward, while the lowest spine
		//     joint leans to the outside. Leaning into a curve the line above has already taken her to the outside of the bike
		//     (Params::upright), a third of it in that joint: only what is missing is added.
		if (bars != 0.0f) {
			const float had = std::atan2(VMath::Dot(torsoUp, right), VMath::Dot(torsoUp, up)) / 3.0f;  // + = to the right
			const float out = outer == 1 ? std::max(st.spineOut * bars - std::max(had, 0.0f), 0.0f) :
			                               std::min(st.spineOut * bars - std::min(had, 0.0f), 0.0f);
			const float lean = st.chestLean * std::fabs(bars);
			const Mat3  chest = Quat::AxisAngle(up, st.chestYaw * bars).ToMat3() * Quat::AxisAngle(fwd, -st.chestTilt * bars).ToMat3() *
			                   Quat::AxisAngle(right, -lean).ToMat3();
			const Mat3 low = Quat::AxisAngle(up, st.chestYaw * bars / 3.0f).ToMat3() * Quat::AxisAngle(fwd, out).ToMat3() *
			                 Quat::AxisAngle(right, -lean / 3.0f).ToMat3();
			Vec3  ax;
			float ang;
			AxisAngleOf(chest * low.Transposed(), ax, ang);
			const Mat3 half = Quat::AxisAngle(ax, ang * 0.5f).ToMat3();
			s.RotateWorld(kSpine1, low);
			s.RotateWorld(kSpine2, half);
			s.RotateWorld(kChest, half);
		}

		// 2c. turned round to look back (reversing, build 77): the chest turns at least torsoYawDeg, counting what the bars already turned it,
		//     a third in each spine bone like the steering's turn; the elbows and the head go with it below
		const float have = st.chestYaw * bars;
		float       turned = t.torsoYawDeg * kDeg;
		turned = turned > 0.0f ? std::max(0.0f, turned - std::max(have, 0.0f)) : std::min(0.0f, turned - std::min(have, 0.0f));
		if (turned != 0.0f) {
			const Mat3 third = Quat::AxisAngle(up, turned / 3.0f).ToMat3();
			for (int b : { kSpine1, kSpine2, kChest }) {
				s.RotateWorld(b, third);
			}
		}

		// 3. head: back towards its animation orientation (level with the horizon, looking ahead)
		{
			const Vec3 hu = s.world[kHead].R.Col(0);
			Vec3       axis;
			float      ang;
			AxisAngleOf(RotationFromTo(hu, headUp0), axis, ang);
			s.RotateWorld(kHead, Quat::AxisAngle(axis, ang * p.headLevel).ToMat3());
		}
		// the chest has already carried it part of the way round
		if (const float yaw = t.headYawDeg * kDeg - have - turned; yaw != 0.0f) {
			s.RotateWorld(kNeck, Quat::AxisAngle(kWorldUp, 0.3f * yaw).ToMat3());
			s.RotateWorld(kHead, Quat::AxisAngle(kWorldUp, 0.7f * yaw).ToMat3());
		}

		// 3b. shoulders: the collarbones stay as she stands; ShoulderDownDeg/ShoulderBackDeg can turn them down and back from there
		for (const int cb : { kLCollar, kRCollar }) {
			const Vec3 d = s.world[cb].R.Col(0).Normalized();  // towards the shoulder
			Vec3       ax = VMath::Cross(d, -up);
			if (ax.Length() > 1e-3f && p.clavicleDownDeg != 0.0f) {
				s.RotateWorld(cb, Quat::AxisAngle(ax.Normalized(), p.clavicleDownDeg * kDeg).ToMat3());
			}
			const Vec3 d2 = s.world[cb].R.Col(0).Normalized();
			ax = VMath::Cross(d2, -fwd);
			if (ax.Length() > 1e-3f && p.clavicleBackDeg != 0.0f) {
				s.RotateWorld(cb, Quat::AxisAngle(ax.Normalized(), p.clavicleBackDeg * kDeg).ToMat3());
			}
		}
		// the outer shoulder goes with its grip, forward and up
		if (bars != 0.0f) {
			const Vec3  cu = s.world[kChest].R.Col(0).Normalized();
			const Vec3  across = (s.world[kRUpper].t - s.world[kLUpper].t).Normalized();
			const Vec3  cf = VMath::Cross(cu, across).Normalized();
			s.RotateWorld(outer == 1 ? kRCollar : kLCollar,
				Quat::AxisAngle(cf, -st.outerUp * bars).ToMat3() * Quat::AxisAngle(cu, st.outerForward * bars).ToMat3());
		}

		// 4. hands on the grips; they turn with the bars
		const Vec3 barUp = t.barTurn * up;
		const Vec3 barFwd = t.barTurn * fwd;
		const Mat3 poleYaw = Quat::AxisAngle(up, have + turned).ToMat3();  // the elbows go round with her chest
		const int  arm[2][3] = { { kLUpper, kLFore1, kLHand }, { kRUpper, kRFore1, kRHand } };
		for (int side = 0; side < 2; ++side) {
			const Vec3 g = t.gripAxis[side].Normalized();
			const Vec3 back = t.handOut[side].Length() > 0.5f ? t.handOut[side] : barUp;  // build 158
			Vec3       u = back - g * VMath::Dot(back, g);
			u = u.Length() > 1e-3f ? u.Normalized() : AnyPerpendicular(g);
			Vec3 f0 = VMath::Cross(g, u);
			if (VMath::Dot(f0, barFwd) < 0) {
				f0 = -f0;
			}
			const float a = p.fingerDownDeg * kDeg + std::fabs(bars) * (side == outer ? -st.outerRoll : st.innerRoll);
			const Vec3  f = f0 * std::cos(a) - u * std::sin(a);   // fingers
			const Vec3  pn = -u * std::cos(a) - f0 * std::sin(a);  // palm normal (palm towards the grip)
			const Vec3  wrist = t.grip[side] - pn * p.palmGap - f * p.wristBack;
			// still out of reach (the inner hand when the bike leans hard and she stays more upright): swing the collarbone so the
			// shoulder comes towards the grip, instead of a short hand
			{
				const int   cb = side == 0 ? kLCollar : kRCollar;
				const float l1 = (s.world[arm[side][1]].t - s.world[arm[side][0]].t).Length();
				const float l2 = (s.world[arm[side][2]].t - s.world[arm[side][1]].t).Length();
				const float maxD = (l1 + l2) * p.reach;
				float       dd = (wrist - s.world[arm[side][0]].t).Length();
				const Vec3  c0 = s.world[cb].t;
				Vec3        ax = VMath::Cross(s.world[arm[side][0]].t - c0, wrist - c0);
				if (dd > maxD && p.shoulderReachDeg > 0.0f && ax.Length() > 1e-4f) {
					const Mat3 step = Quat::AxisAngle(ax.Normalized(), 1.0f * kDeg).ToMat3();
					for (float deg = 1.0f; deg <= p.shoulderReachDeg && dd > maxD; deg += 1.0f) {
						s.RotateWorld(cb, step);
						dd = (wrist - s.world[arm[side][0]].t).Length();
					}
				}
			}
			const Vec3  shoulder = s.world[arm[side][0]].t;
			const Vec3  pole = shoulder + (poleYaw * ((side == 0 ? -right : right) * p.elbowOut - up - fwd * 0.35f)) * 50.0f;
			r.armReachShort[side] = TwoBone(s, arm[side][0], arm[side][1], arm[side][2], wrist, pole, p.reach);
			// hand axes: +X along the fingers, -Y out of the palm
			const Vec3 hy = -pn;
			const Mat3 HR = FromCols(f, hy, VMath::Cross(f, hy));

			// the arm's roll is shared out as in the game's own animations (fitted on 260 of them): the first upper arm twist
			// bone takes the upper arm's roll back out, the second puts half of it in again; the wrist's roll is split
			// evenly over the two forearm twist bones and the hand
			const int  fore2 = side == 0 ? kLFore2 : kRFore2;
			const int  twist = side == 0 ? kLTwist1 : kRTwist1;
			const Mat3 hand0 = rest[fore2].R * rest[fore2 + 1].R * rest[arm[side][2]].R;  // the hand at rest, seen from the forearm
			const float wristRoll = RollOf(hand0.Transposed() * (s.world[arm[side][1]].R.Transposed() * HR));
			const float upperRoll = RollOf(rest[arm[side][0]].R.Transposed() * s.local[arm[side][0]].R);
			s.local[fore2].R = rest[fore2].R * RollX(wristRoll / 3.0f);
			s.local[fore2 + 1].R = rest[fore2 + 1].R * RollX(wristRoll / 3.0f);
			s.local[twist].R = rest[twist].R * RollX(-0.9f * upperRoll);
			s.local[twist + 1].R = rest[twist + 1].R * RollX(0.45f * upperRoll);
			s.UpdateWorld(fore2);
			s.SetWorldRotation(arm[side][2], HR);

			// the fingers closed round the grip, as posed on the real bike; build 81: the fingertips and the thumb bent further onto it
			if (p.fingers) {
				const int base = side == 0 ? kLF11 : kRF11;
				for (int k = 0; k < 15; ++k) {  // Finger11, 12, 13 (the thumb), 21, ... 53: finger k / 3, its joint k % 3 from the hand
					const auto& q = kGripFingers[base - kLF11 + k];
					const int   joint = k % 3;
					const float more = k < 3 ? p.thumbBendDeg * (joint == 1 ? 0.4f : joint == 2 ? 0.6f : 0.0f) : (joint == 2 ? p.fingerTipBendDeg : 0.0f);
					s.local[base + k].R = Quat{ q[0], q[1], q[2], q[3] }.ToMat3() * Quat::AxisAngle({ 0, 0, 1 }, -more * kDeg).ToMat3();
				}
				s.UpdateWorld(base);
			}
		}

		// 5. feet on the pegs, knees forward and a little out
		const int leg[2][3] = { { kLThigh, kLCalf, kLFoot }, { kRThigh, kRCalf, kRFoot } };
		for (int side = 0; side < 2; ++side) {
			const Vec3 out = side == 0 ? -right : right;
			const Vec3 hip = s.world[leg[side][0]].t;
			Vec3       ankle = t.peg[side] + up * p.ankleUp - fwd * p.ankleBack;
			Mat3       foot = footR[side];
			float      kneeOut = p.kneeOut;
			if (const float u = t.footSwing[side]; u >= 0.0f) {
				// Build 165: off the ground behind her, and forwards onto the peg
				ankle = FootDown::SwingAnkle(t.footFrom[side], t.footGoing[side], ankle, out, up, u);
				foot = VMath::Slerp(ToQuat(t.footLeft[side]), ToQuat(foot), FootDown::Smooth(u)).ToMat3();
			} else if (const float down = t.footPlanted[side] ? 1.0f : std::clamp(t.footDown[side], 0.0f, 1.0f); down > 0.0f) {
				// Build 160 (FootDown.h): on the ground she stands on the front of her foot, the knee a little bent; the heel is as high as
				// the leg needs it, so as the bike sways the knee keeps its bend and the foot stays where it is. Raised ground: the sole flat.
				// Build 165: what stays is the front of the sole, so that the heel rolls up over it as the bike pulls away.
				const Vec3 n = t.footUp[side].Normalized();
				// the sole along the ground, turned outwards as it is on the peg, and the heel up
				const Mat3  flat = RotationFromTo(up, n) * foot;
				Vec3        toes = flat.Col(0) - n * VMath::Dot(flat.Col(0), n);
				toes = toes.Length() > 1e-3f ? toes.Normalized() : fwd;
				const float most = ((s.world[leg[side][1]].t - hip).Length() + (s.world[leg[side][2]].t - s.world[leg[side][1]].t).Length()) * FootDown::kStraight;
				const auto  heel = FootDown::HeelFor(hip - t.footAt[side], toes, n, most);
				const Vec3  stand = t.footAt[side] + FootDown::AnkleFrom(heel.tip, toes, n);
				// off the peg backwards first, a little out and up so the toes clear it, and then down; the same way back
				const Vec3  way = stand - ankle;
				const float drop = VMath::Dot(way, up);
				const float round = std::sin(down * 3.14159265f);
				ankle += (way - up * drop) * (down * (2.0f - down)) + up * (drop * std::pow(down, 2.2f) + 1.5f * round) + out * (3.0f * round);
				const Vec3 axis = VMath::Cross(n, toes);
				const Mat3 ground = Quat::AxisAngle(axis, heel.tip * kDeg).ToMat3() * flat;
				foot = VMath::Slerp(ToQuat(foot), ToQuat(ground), down).ToMat3();
				r.ankle[side] = ankle;
				r.foot[side] = foot;
				r.heelAxis[side] = axis;
				r.heelUp[side] = heel.tip;
				r.heelReaches[side] = heel.reaches;
			}
			kneeOut += (FootDown::kKneeOut - kneeOut) * std::clamp(t.footDown[side], 0.0f, 1.0f);
			const Vec3 pole = hip + (fwd + up * 0.5f + out * kneeOut) * 50.0f;
			r.legReachShort[side] = TwoBone(s, leg[side][0], leg[side][1], leg[side][2], ankle, pole, p.reach);
			s.SetWorldRotation(leg[side][2], foot);
		}

		r.local = s.local;
		return r;
	}

	// Build 205: in a slide the bars point against the lean (build 202). She keeps her upper body more upright than the bike, so the grip on the
	// low side went out of her arm's reach, by up to 13 cm, the collarbone's swing used up. Then she goes along with the bike just as far as
	// that arm needs, and comes back up gently (Driver.cpp, kAlongBackSec). With both hands reaching, the pose is what it always was.
	Result Solve(Skeleton s, const Targets& t, const Params& p)
	{
		constexpr float kReached = 0.01f;  // units: a tenth of a millimetre
		const auto      misses = [](const Result& a_r) { return std::max(a_r.armReachShort[0], a_r.armReachShort[1]); };
		float           lo = std::clamp(t.along, 0.0f, 1.0f), hi = 1.0f;
		Result          r = SolveWith(s, t, p, lo);
		r.along = lo;
		float short0 = misses(r);
		if (t.along < 0.0f || short0 <= kReached) {
			return r;
		}
		// along the line through the last two tries that missed, to where half of kReached is left; a try that reaches with room to spare is
		// the upper end. Three or four tries as a rule.
		float at = std::min(lo + short0 / 14.0f, hi);
		for (int i = 0; i < 14; ++i) {
			r = SolveWith(s, t, p, at);
			r.along = at;
			const float miss = misses(r);
			if (miss > 0.0f && miss <= kReached) {
				break;
			}
			if (miss <= 0.0f) {
				hi = at;
			} else if (at >= hi) {
				break;  // all of it: the nearest she gets
			} else {
				const float slope = (short0 - miss) / (at - lo);
				lo = at;
				short0 = miss;
				at = slope > 0.0f ? std::min(at + (miss - 0.5f * kReached) / slope, 1.0f) : hi;
				if (at < hi || hi >= 1.0f) {
					continue;
				}
			}
			if (hi - lo < 0.0005f) {
				break;
			}
			at = (lo + hi) * 0.5f;
		}
		return r;
	}
}
