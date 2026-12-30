#pragma once

// Build 179: getting on seen as a movement: from behind (a quick mount with two steps of run-up), from the left, or from the right (the left one mirrored).
// Arli's own movements, read out of two clips and put onto her skeleton (tools\mocap\). They are in a file of their own beside the plugin, Roadworthy_Mounts.bin
// (made by tools\mocap\to_game.py), so one can be changed without a new plugin; without the file she gets on at once, as up to build 178.
// Build 181: and getting off, to the left or the right (Arli: "Do you think the side mount will work in reverse for getting off?"): made for it from the same clip, played backwards.
// Only her drawn body moves: she is on the seat for the game from the first moment, as before, and nothing of this gets into a save.
// Engine independent (numbers and the pose code's skeleton only), tested by tools\simtest\mounts.cpp.

#include "RiderPose.h"

#include <array>
#include <string>
#include <vector>

namespace MountMove
{
	using VMath::Mat3;
	using VMath::Quat;
	using VMath::Vec3;

	enum Way : int
	{
		kBack,
		kLeft,
		kRight,
		kOnWays,
		kOffLeft = kOnWays,  // build 181, both played from their end to their beginning
		kOffRight,
		kWays
	};
	const char* Name(int a_way);

	inline constexpr int   kMoveBones = Rider::kBoneCount + 2;  // the pose code's bones, then the left and the right toe joint
	inline constexpr int   kMostStands = 4;
	inline constexpr float kHighest = 10.5f, kLowest = -14.0f;  // units (15 cm up, 20 down): the ground at her feet against the bike's wheels; beyond it, not this way
	inline constexpr float kStep = 10.5f;                       // and between one of her steps and the next

	// a foot standing: which (0 left, 1 right), from when to when, and where the front of its sole is, in the bike's model (units; x left, y back)
	struct Stand
	{
		int   foot{ 0 };
		float from{ 0.0f }, to{ 0.0f };
		float x{ 0.0f }, y{ 0.0f };
	};

	struct Frame
	{
		Vec3                         hips;  // in the bike's model (units)
		std::array<Quat, kMoveBones> turn;  // COM's in the bike's model, the others' against their parent
	};

	struct Move
	{
		float              fps{ 0.0f };
		float              length{ 0.0f };              // s
		float              over{ 0.0f };                // from here on it goes over into the riding pose as it is at that moment
		float              sits{ 0.0f };                // she is on the seat
		float              hold[2]{ 0.0f, 0.0f };       // each hand comes to rest on the bike
		float              rootX{ 0.0f }, rootY{ 0.0f };  // getting off: where she stands in the end, in the bike's model (units)
		std::vector<Stand> stands;                      // by when they end
		std::vector<Frame> frames;

		Frame At(float a_t) const;  // smooth between the pictures
	};

	// the ground where she stands, against the bike's wheels (units, one for each of Move::stands)
	using Ground = std::array<float, kMostStands>;

	// reads the file; what is wrong with it, or nothing
	std::string Load(const std::string& a_file);
	const Move* Get(int a_way);  // nullptr: the file isn't there

	// which ways to try, the first one first: she stands so far to the right of the bike's middle and ahead of it (m)
	std::array<int, kOnWays> Order(float a_right, float a_ahead);

	float BodyUp(const Move& a_move, const Ground& a_ground, float a_t);              // how far the ground lifts her body (units)
	float FootUp(const Move& a_move, const Ground& a_ground, int a_foot, float a_t);  // and each foot
	float Over(const Move& a_move, float a_t);                                        // 0 the movement, 1 the riding pose

	struct Posed
	{
		std::array<Rider::Xf, Rider::kBoneCount> local;
		Mat3                                     toe[2];  // the toe joints' turns against their foot
		float                                    toeShare{ 1.0f };  // how much of them: the rest is the game's
		float                                    legShort{ 0.0f }, armShort{ 0.0f };  // units
	};
	// Build 234: the bike as it is drawn, leaning on its stand with the bars turned, while a_bike stands upright: her hands go with what they hold (SideStand.h)
	struct Drawn
	{
		Rider::Xf bike;      // the model in the world
		Rider::Xf fork;      // the part the bars belong to
		Vec3      forkBase;  // and where that is in the model
	};
	// a_skel: her skeleton as it is (the root and every bone's place against its parent); a_bike: the bike's model in the world, upright; a_riding: the riding pose at this moment
	Posed Pose(Rider::Skeleton a_skel, const Move& a_move, const Ground& a_ground, float a_t, const Rider::Xf& a_bike, const std::array<Rider::Xf, Rider::kBoneCount>& a_riding, const Drawn* a_drawn = nullptr);

	// ------------------------------------------------------------------ getting off (build 181)
	inline constexpr float kStands = 0.4f;     // s: the last of it goes over into the pose the game has her stand in there
	inline constexpr float kFeetOff = 12.0f;   // units (17 cm): so far from where the movement has them she sets her feet down, to have them where that pose does
	inline constexpr float kDrop = 4.0f;       // units (6 cm) she comes down at most to ground that is too low for her leg; from there her foot reaches it as she gets off the seat
	inline constexpr float kInAFight = 1.25f;  // so much faster (Arli: "maybe slightly faster if in combat?"); since build 209 getting on too

	struct Standing
	{
		Rider::Xf                                root;  // where the bone her COM hangs on will be in the world once she's off
		std::array<Rider::Xf, Rider::kBoneCount> local; // and the game's own pose of her at this moment
	};
	// the ball of a foot in a pose
	Vec3 Ball(const Rider::Skeleton& a_skel, int a_side);
	// a_t goes from the movement's length down to 0. a_bike: upright, whatever tilt it is drawn with; a_foot: the ball of the foot she stands up on, in the bike's model, if it is on the ground already
	Posed PoseOff(const Rider::Skeleton& a_skel, const Move& a_move, const Ground& a_ground, float a_t, const Rider::Xf& a_bike, const std::array<Rider::Xf, Rider::kBoneCount>& a_riding, const Standing& a_standing, const Vec3* a_foot, const Drawn* a_drawn = nullptr);
}
