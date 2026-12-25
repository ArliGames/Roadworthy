#pragma once

#include <cstdint>

#include "Platform.h"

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
		kJump,  // build 202: the hand brake while riding, Space in a new game (nobody jumps on the bike)
		kTotal
	};

	// what the game has on each: read when she gets on, so a change in the game's settings counts from the next ride
	void Learn();

	// held now, on the keyboard or a mouse button
	bool Down(Action a_action);

	// Build 191: the controller, too, is the game's own: the one it plays with (it keeps the first it finds until that one is unplugged), and the
	// buttons the player has given Activate and Pipboy (A and B in a new game). Steering and gas stay on the left stick and the triggers.
	Platform::Pad Pad();
	bool          PadDown(const Platform::Pad& a_pad, Action a_action);  // kActivate, kPipboy or kJump, which here is the hand brake's own button

	struct PadButtons
	{
		std::uint16_t activate{ 0x1000 };  // A
		std::uint16_t pipboy{ 0x2000 };    // B
		std::uint16_t handBrake{ 0x0100 };  // LB: the right finger stays on the gas and both thumbs on the sticks
	};

	// The game's number for a button is XInput's bit; the triggers are 9 and 10, the sticks 11 and 12, 0xFF is none
	constexpr bool IsPadButton(int a_key) { return a_key > 0 && a_key <= 0x8000 && (a_key & (a_key - 1)) == 0 && a_key != 0x0400 && a_key != 0x0800; }

	// What the game has on Activate and Pipboy, as buttons to ride with. A trigger can't be one (it's the gas or the brake), nor nothing: then
	// it's the usual button, or the other usual one if the player has that on the other of the two.
	constexpr PadButtons ButtonsFor(int a_activate, int a_pipboy)
	{
		PadButtons b;
		const bool act = IsPadButton(a_activate), pip = IsPadButton(a_pipboy) && !(act && a_pipboy == a_activate);
		if (act) b.activate = static_cast<std::uint16_t>(a_activate);
		if (pip) b.pipboy = static_cast<std::uint16_t>(a_pipboy);
		if (!act && b.activate == b.pipboy) b.activate = 0x2000;
		if (!pip && b.activate == b.pipboy) b.pipboy = 0x1000;
		// build 202: LB is V.A.T.S. on foot, which is off on the bike. If the player has one of the two above on it: RB, off too; both taken: X
		for (const int free : { 0x0100, 0x0200, 0x4000 }) {
			if (free != b.activate && free != b.pipboy) {
				b.handBrake = static_cast<std::uint16_t>(free);
				break;
			}
		}
		return b;
	}

	const char* PadButtonName(int a_button);

	// A key is all or nothing, and over 0.9 the rear tyre spins at every start (Vehicle.cpp). So the key alone gives 0.9, and with Sprint held
	// it's floored. With the brake held too it's all of it: that's a burnout, as with both triggers.
	constexpr float kGas = 0.9f;
	constexpr float Throttle(bool a_forward, bool a_sprint, bool a_brake) { return !a_forward ? 0.0f : a_sprint || a_brake ? 1.0f : kGas; }
}
