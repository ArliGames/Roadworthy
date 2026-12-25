#pragma once

// Procedural riding pose for a FO4 (human) skeleton. Engine independent so the offline checker can run the same code.
// Rotations here are ordinary column-vector matrices (world = parentWorld * local, columns = the bone's axes in its
// parent / world). Positions in game units. FO4 bones point along their local +X.

#include "VMath.h"

#include <array>
#include <string>
#include <vector>

namespace Rider
{
	using VMath::Mat3;
	using VMath::Quat;
	using VMath::Vec3;

	struct Xf
	{
		Mat3  R;
		Vec3  t;
		float s{ 1.0f };
	};

	// bones the pose touches, parents before children
	enum Bone : int
	{
		kCOM,
		kPelvis,
		kLThigh,
		kLCalf,
		kLFoot,
		kRThigh,
		kRCalf,
		kRFoot,
		kSpine1,
		kSpine2,
		kChest,
		kNeck,
		kHead,
		kLCollar,
		kLUpper,
		kLFore1,
		kLFore2,
		kLFore3,
		kLHand,
		kRCollar,
		kRUpper,
		kRFore1,
		kRFore2,
		kRFore3,
		kRHand,
		kLTwist1,  // upper arm twist bones (optional): share out the arm's roll under the sleeve
		kLTwist2,
		kRTwist1,
		kRTwist2,
		kLF11,
		kLF12,
		kLF13,
		kLF21,
		kLF22,
		kLF23,
		kLF31,
		kLF32,
		kLF33,
		kLF41,
		kLF42,
		kLF43,
		kLF51,
		kLF52,
		kLF53,
		kRF11,
		kRF12,
		kRF13,
		kRF21,
		kRF22,
		kRF23,
		kRF31,
		kRF32,
		kRF33,
		kRF41,
		kRF42,
		kRF43,
		kRF51,
		kRF52,
		kRF53,
		kBoneCount
	};

	const char* BoneName(int a_bone);   // default skeleton names (FO4 human)
	int         DefaultParent(int a_bone);  // -1 = the skeleton root above COM

	struct Targets
	{
		Xf   root;                  // world transform of COM's parent (the skeleton root)
		Mat3 bike;                  // bike axes in world: columns right, forward, up
		Vec3 pelvis;                // where the pelvis bone should be
		Vec3 grip[2];               // 0 left, 1 right: middle of the grips
		Vec3 gripAxis[2];           // along each grip, pointing outwards (away from the bike's centre)
		Vec3 peg[2];                // foot pegs
		// build 160 (FootDown.h), standing still: how far each foot is off its peg towards the ground (0..1; the bike's tilt and her hips go with it), the spot
		// on the ground where the front of its sole goes, and the ground's normal there
		float footDown[2]{ 0.0f, 0.0f };
		Vec3  footAt[2];
		Vec3  footUp[2]{ { 0, 0, 1 }, { 0, 0, 1 } };
		// build 165, pulling away: it stands on that spot however far footDown is, then (footSwing 0..1, < 0 = not) it swings from where the ankle was, going
		// so far in the whole time, the foot as it left the ground, back to its peg
		bool  footPlanted[2]{ false, false };
		float footSwing[2]{ -1.0f, -1.0f };
		Vec3  footFrom[2], footGoing[2];
		Mat3  footLeft[2];
		Mat3 barTurn;               // how the handlebars are turned from straight ahead (a rotation in world)
		// build 158, the passenger: the back of each hand points this way, for hands laid on someone's waist instead of round a grip
		// (gripAxis is then across the fingers). 0 = the bars' up, as her hands on the grips always were.
		Vec3 handOut[2]{ { 0, 0, 0 }, { 0, 0, 0 } };
		// secondary motion (all optional)
		Vec3  torsoUp{ 0, 0, 0 };   // where the upper body's "up" should point (0 = from Params::upright and the bike)
		float along{ -1.0f };       // build 205: her upper body goes along with the bike (0 not, 1 all the way) as far as a hand that can't reach its grip needs, at least this far; < 0 = never
		float pelvisLift{ 0.0f };   // units along the bike's up (bounce)
		float extraLeanDeg{ 0.0f }; // added to Params::leanForwardDeg (acceleration/braking)
		float headYawDeg{ 0.0f };   // head (and a little of the neck) looks this far into the curve, seen from the bike, + = left
		float torsoYawDeg{ 0.0f };  // the upper body turns at least this far about the bike's up, + = left; what the bars already turned it counts
		                            // (looking back while reversing, build 77)
	};

	// Her upper body following the handlebars, per degree they are turned (agreed with Arli on pictures, 2026-12-12; made in
	// tools\posing\steer_body.py, agreed()). Outer = the side whose grip the bars take away and lift.
	struct Steering
	{
		float chestYaw{ 0.6f };     // chest turns with the bars
		float chestTilt{ 0.25f };   // shoulders tilt into the turn, like the bars do
		float chestLean{ 0.25f };   // and lean forward
		float spineOut{ 0.65f };    // the lowest spine joint leans to the outside, so her weight stays near the outer grip
		float hipsOut{ 0.15f };     // hips slide to the outside (units)
		float outerForward{ 0.3f }; // outer collarbone forward
		float outerUp{ 0.15f };     // ... and up
		float innerRoll{ 1.0f };    // the hands turn round their grips to keep the wrists straighter: inner fingers down,
		float outerRoll{ 0.33f };   // outer fingers up
		float headYaw{ 0.5f };      // head looks at least this far into the turn (Targets::headYawDeg, filled in by the driver)
	};

	struct Params
	{
		float upright{ 0.7f };          // share of the bike's lean/pitch the spine takes back out (0 = leans with the bike)
		float leanForwardDeg{ 23.0f };  // upper body leans towards the bars
		float headLevel{ 0.8f };        // how much the head keeps its animation orientation (level with the horizon) against the torso's tilt
		float fingerDownDeg{ -1.5f };   // fingers point forward and this far down over the grip
		float wristBack{ 6.4f };        // wrist sits this far back from the grip centre along the fingers (units)
		float palmGap{ 3.29f };         // palm centre sits this far from the grip centre (grip radius, units)
		float ankleUp{ 7.0f };          // ankle above the peg (units, bike up)
		float ankleBack{ 4.0f };        // ankle behind the peg (units, bike forward)
		float kneeOut{ 1.0f };          // knee pole: forward 1, up 0.5, outward this
		float elbowOut{ 0.55f };        // elbow pole: outward this, down 1, back 0.35
		float reach{ 0.995f };          // never straighten a limb beyond this share of its length
		float shoulderReachDeg{ 30.0f }; // a grip out of reach: the collarbone swings the shoulder towards it, up to this
		float clavicleDownDeg{ 0.0f };  // collarbones turned down from how she stands ...
		float clavicleBackDeg{ 0.0f };  // ... and back
		bool  fingers{ true };          // closed round the grip (GripPose.inc); false when the skeleton has no finger bones
		// build 81 (Arli chose C on pictures, assets\pose_preview\build81): the grip pose's last finger joints bent this much more, so the
		// fingertips lie on the grip (they stood 0.7 to 1.0 units off it), and the thumb's last two joints this much more between them
		// (2 to 3), so its tip does too (1.2 to 1.4 off); each about the bone's own Z, as GripPose.inc bends them. 0: GripPose.inc as it is.
		float fingerTipBendDeg{ 0.0f };
		float thumbBendDeg{ 0.0f };
		// build 79b: her hips (COM) tilted back by this much about her right before anything else, as the game's standing animation
		// had them seen from outside (4.0 to 4.6 in every ride recording since build 16; 0 seen through her eyes). With the pose from
		// the rest pose this keeps her as Arli knows her from outside, in both views.
		float hipsBackDeg{ 0.0f };
		Steering steer;
	};

	// Looking back over a shoulder while the bike rolls backwards (build 77; Arli chose it on pictures: head 70 deg, upper body 15).
	// Over the shoulder on the side she steers to, the way the tail swings when backing up; straight back over her right one. She keeps
	// the side until the bars go clearly the other way, so small corrections don't swing her head across.
	struct LookBack
	{
		static constexpr float kStartMS = 0.3f;  // backwards faster than this (about 1 km/h): she turns round
		static constexpr float kStopMS = 0.1f;   // slower than this, or forwards: she looks ahead again
		static constexpr float kSideDeg = 8.0f;  // the bars at least this far to one side choose that shoulder (full lock is about 30)
		int side{ 0 };                           // 0 = ahead, +1 = over her left shoulder, -1 = over her right

		// a_backMS: the bike's speed backwards along itself (m/s, negative = forwards); a_barsDeg: the handlebars as drawn, + = left.
		// Returns true when she turns to the other side or back to the front.
		bool Update(bool a_riding, float a_backMS, float a_barsDeg)
		{
			const int was = side;
			if (!a_riding || a_backMS < kStopMS) {
				side = 0;
			} else if (side == 0) {
				if (a_backMS > kStartMS) {
					side = a_barsDeg > kSideDeg ? 1 : -1;
				}
			} else if (a_barsDeg > kSideDeg) {
				side = 1;
			} else if (a_barsDeg < -kSideDeg) {
				side = -1;
			}
			return side != was;
		}
	};

	struct Result
	{
		std::array<Xf, kBoneCount> local;  // posed local transforms (column form)
		float armReachShort[2]{};          // how far the wrist stayed short of its target (units), left/right
		float legReachShort[2]{};
		float along{ 0.0f };               // build 205: how far her upper body went along with the bike (0..1)
		// build 165, with a foot on the ground (world): its ankle, the foot, what its heel turns about and how far that is up
		Vec3  ankle[2];
		Mat3  foot[2];
		Vec3  heelAxis[2];
		float heelUp[2]{};
		bool  heelReaches[2]{ true, true };
	};

	class Skeleton
	{
	public:
		std::array<int, kBoneCount> parent{};  // index into the bones, -1 = root
		std::array<Xf, kBoneCount>  local{};
		std::array<Xf, kBoneCount>  world{};
		Xf                          root;

		void UpdateWorld(int a_from = 0);
		void SetWorldRotation(int a_bone, const Mat3& a_R);
		void SetWorldPosition(int a_bone, const Vec3& a_t);
		void RotateWorld(int a_bone, const Mat3& a_Q) { SetWorldRotation(a_bone, a_Q * world[a_bone].R); }
		bool IsDescendant(int a_bone, int a_of) const;
	};

	constexpr float kAlongBackSec = 0.7f;  // build 205: with her hands reaching again she straightens up at this pace (from all the way; s)

	// a_skel holds the animation pose (locals + root); returns the riding pose's locals
	Result Solve(Skeleton a_skel, const Targets& a_t, const Params& a_p);

	// build 179 (MountMove.cpp): a limb's end (hand or foot) put somewhere near where it is, the joint between bending the way it does and the end turned as it was.
	// Returns how far short of it the limb stays (units).
	float MoveEnd(Skeleton& a_skel, int a_upper, int a_middle, int a_end, const Vec3& a_to);

	// math helpers shared with the game side
	Mat3 RotationFromTo(const Vec3& a_from, const Vec3& a_to);
	Quat ToQuat(const Mat3& a_R);
	Mat3 Orthonormalized(const Mat3& a_R);
}
