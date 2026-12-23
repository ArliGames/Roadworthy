#pragma once

// Build 152: the keys of riding are the game's own, as the player has set them (Arli agreed, 2026-12-18): Forward gives gas, Back brakes and
// reverses, StrafeLeft and StrafeRight steer, Activate held gets off, Pipboy held is the headlight's switch. Up to build 151 only the arrow
// keys drove (the ini's [Keys], still there beside these), and getting off and the headlight were on E and Tab whatever the player had set.
namespace GameKeys
{
	enum Action : int
	{
		kForward,
		kBack,
		kLeft,
		kRight,
		kSprint,
		kActivate,
		kPipboy,
		kTotal
	};

	// what the game has on each: read when she gets on, so a change in the game's settings counts from the next ride
	void Learn();

	// held now, on the keyboard or a mouse button
	bool Down(Action a_action);

	// A key is all or nothing, and over 0.9 the rear tyre spins at every start (Vehicle.cpp). So the key alone gives 0.9, and with Sprint held
	// it's floored. With the brake held too it's all of it: that's a burnout, as with both triggers.
	constexpr float kGas = 0.9f;
	constexpr float Throttle(bool a_forward, bool a_sprint, bool a_brake) { return !a_forward ? 0.0f : a_sprint || a_brake ? 1.0f : kGas; }
}
