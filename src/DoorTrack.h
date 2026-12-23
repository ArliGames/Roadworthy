#pragma once

#include "Vehicle.h"

#include <algorithm>
#include <cmath>
#include <vector>

// Builds 177 and 178: riding into one of the game's automatic doors (Diamond City's gate, Vault 81, a cave ... 24 of them are outdoors; tools\doors\load_doors.py lists
// them). Such a door is an invisible marker: up to 5 m from it the game fades out and takes HER to the other side, not what she rides. Up to build 177 they did nothing
// on the bike, which got through the marker into the closed end behind it and was stuck there: walking up to it she's taken in (a player's report; Arli had the same).
// Now they take her as on foot (Driver.cpp AutoDoorAskHook), and she gets off in front of the door, as somebody who parks and walks in: the bike goes back to a place it
// has just been ridden over, far enough from the door to be walked up to, and not where she comes out again. This is only how that place is chosen; Driver.cpp
// LeaveBikeAtDoor does it, once, while the screen is dark. Nothing of it is in a save. Numbers only, tested by tools\simtest\doors.cpp.
namespace DoorTrack
{
	using VMath::Quat;
	using VMath::Vec3;

	inline constexpr float kStepM = 1.0f;      // a place of the ride is kept every metre ...
	inline constexpr int   kKeep = 80;         // ... the last so many: the half second of fading is 17 m at 120 km/h, and the door's 5 m
	inline constexpr float kSteepest = 0.57f;  // no place steeper than this (sine; 35 degrees), up, down or leaning over
	inline constexpr float kClearM = 8.0f;     // from the door: its 5 m, and room to stand beside the bike outside them
	inline constexpr float kArrivalM = 3.0f;   // from where she comes out of the door again
	inline constexpr float kDriftM = 1.0f;     // it must come to rest within this of the place, or there's no ground any more (a lift gone down)
	inline constexpr float kSettleSec = 3.0f;

	struct Spot
	{
		Vec3 pos;  // the body's place and turn, as the physics has them
		Quat rot;
	};

	// the same way ahead and up or down the slope, without leaning
	inline Quat Upright(const Quat& a_rot)
	{
		const Vec3 f = a_rot.ToMat3().Col(1);
		return (Quat::AxisAngle({ 0, 0, 1 }, std::atan2(-f.x, f.y)) * Quat::AxisAngle({ 1, 0, 0 }, std::asin(std::clamp(f.z, -1.0f, 1.0f)))).Normalized();
	}

	// the places of this ride, the newest last
	class Track
	{
	public:
		void Clear() { _spots.clear(); }
		int  Size() const { return static_cast<int>(_spots.size()); }

		// each frame while riding. a_good: both wheels on the ground, and not in water
		void Note(const Vec3& a_pos, const Quat& a_rot, bool a_good)
		{
			const auto R = a_rot.ToMat3();
			if (!a_good || std::fabs(R.Col(1).z) > kSteepest || std::fabs(R.Col(0).z) > kSteepest || R.Col(2).z <= 0.0f ||
				(!_spots.empty() && (a_pos - _spots.back().pos).Length() < kStepM)) {
				return;
			}
			if (Size() >= kKeep) {
				_spots.erase(_spots.begin());
			}
			_spots.push_back({ a_pos, a_rot });
		}

		// The places to try for a bike that rode into this door, the best first. Only those from before it was nearest to the door: what comes after may lie behind it.
		// The last one clear of the door and of where she comes out; without any (the ride began right there) the furthest from the door.
		std::vector<Spot> Places(const Vec3& a_door, const Vec3* a_out) const
		{
			const auto far = [](const Vec3& a, const Vec3& b) { return (a - b).Length(); };
			int        nearest = -1;
			for (int i = 0; i < Size(); ++i) {
				if (nearest < 0 || far(_spots[i].pos, a_door) <= far(_spots[nearest].pos, a_door)) {
					nearest = i;
				}
			}
			std::vector<Spot> clear, rest;
			for (int i = nearest; i >= 0; --i) {
				const bool out = a_out && far(_spots[i].pos, *a_out) < kArrivalM;
				if (!out) {
					(far(_spots[i].pos, a_door) >= kClearM ? clear : rest).push_back(_spots[i]);
				}
			}
			std::stable_sort(rest.begin(), rest.end(), [&](const Spot& a, const Spot& b) { return far(a.pos, a_door) > far(b.pos, a_door); });
			clear.insert(clear.end(), rest.begin(), rest.end());
			return clear;
		}

	private:
		std::vector<Spot> _spots;
	};

	// Lets a bike come to rest at a_spot by its own physics, brakes on, all at once. a_bike: a copy of the real one. False if it doesn't stay there.
	inline bool Settle(Moto::Vehicle& a_bike, const Spot& a_spot, const Moto::RayFn& a_ray, const Moto::NearFn& a_near)
	{
		constexpr float  kFrame = 1.0f / 60.0f;
		Moto::DriveInput parked;
		parked.handbrake = true;
		a_bike.ResetTo(a_spot.pos, Upright(a_spot.rot));
		for (float t = 0.0f; t < kSettleSec; t += kFrame) {
			a_bike.Advance(kFrame, parked, a_ray, a_near);
			if ((a_bike.State().pos - a_spot.pos).Length() > kDriftM || a_bike.StateProblem()) {
				return false;
			}
			if (t > 0.2f && a_bike.IsResting()) {
				return true;
			}
		}
		return a_bike.WheelsInContact() == a_bike.NumWheels();  // still rocking a little: it goes on doing that where it stands
	}

	// the first of the places where the bike stays; a_bike stands there then. How many were tried in a_tried
	inline bool Choose(const std::vector<Spot>& a_places, Moto::Vehicle& a_bike, const Moto::RayFn& a_ray, const Moto::NearFn& a_near, int& a_tried)
	{
		constexpr int kMost = 12;
		a_tried = 0;
		for (const auto& place : a_places) {
			if (a_tried == kMost) {
				break;
			}
			++a_tried;
			if (Settle(a_bike, place, a_ray, a_near)) {
				return true;
			}
		}
		return false;
	}
}
