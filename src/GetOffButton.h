#pragma once

// Build 180: when the Activate button gets her off the bike. Numbers only, tested by tools\simtest\getoff.cpp.
// Hold, as since build 152: held for a while. Press, Arli: "A single click button dismount option instead of the current hold": pressed and let go; holding
// it does it too. It is the letting go that counts, because on foot the game activates what she looks at when the button is let go (DE0E40, ID 2234894), and
// a companion even if the press wasn't made on foot: so she is off only once the game has seen it let go, one frame later, and one click does one thing.
struct GetOffButton
{
	static constexpr double kGap = 0.25;  // s without a look: a menu had stopped the game, what was pressed in it isn't meant for the bike

	bool   armed{ false };   // it was up since she got on: the press that got her on doesn't count
	bool   clicked{ false };  // let go in the last look
	double since{ -1.0 };    // when it was pressed; below 0: it isn't
	double looked{ -1.0 };

	// one look a frame; true: she gets off. a_allowed: no menu has the button, and the game is in front
	bool Look(bool a_down, bool a_allowed, bool a_press, double a_holdSec, double a_now)
	{
		const bool gap = looked < 0.0 || a_now - looked > kGap;
		const bool click = clicked;
		looked = a_now;
		clicked = false;
		if (a_press && (gap || !a_allowed)) {
			armed = !a_down;  // pressed in a menu: it has to be let go first
			since = -1.0;
			return false;
		}
		if (a_press && click) {
			armed = false;
			return true;
		}
		if (!a_down || !a_allowed) {
			clicked = a_press && since >= 0.0;
			armed = true;
			since = -1.0;
			return false;
		}
		if (!armed) {
			return false;
		}
		if (since < 0.0) {
			since = a_now;
			return false;
		}
		if (a_now - since < a_holdSec) {
			return false;
		}
		armed = false;
		since = -1.0;
		return true;
	}
};
