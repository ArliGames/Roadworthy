#pragma once

#include <cstdint>

// Build 154: the first-time tips, with the game's own Vault Boy box (Arli: "we can use the existing vaultboy animations for them. Mainly the important
// stuff"; "keep the tips context sensitive so we don't hit them with several at once or they will get ignored"). Each comes once per save, at the moment it
// is about. Here: which one, and when (numbers only, tested by tools\simtest\tips.cpp); Tips.cpp shows it.
namespace Tips
{
	enum Tip : int
	{
		kGetOff,     // the first ride, once she has the controls: how to get off
		kRepair,     // the Modify screen's list for the first time: why to look after the parts; shown over that screen
		kHeadlight,  // riding in the dark for the first time
		kWater,      // water has got into the engine for the first time
		kTotal
	};

	inline constexpr double kSeconds[kTotal]{ 10.0, 12.0, 10.0, 10.0 };
	inline constexpr double kApart = 300.0;  // between two of them, but for the Modify screen's, which belongs to it
	inline constexpr double kRead = 4.0;     // the Modify screen's counts as read when the list was open this long with it
	inline constexpr double kSettle = 1.5;   // s on the bike before the first one

	// as it is now
	struct Moment
	{
		double riding{ -1.0 };  // s she has been on the bike with her hands free; below 0: not on it, or putting a core in
		bool   list{ false };   // the Modify screen's list is open
		bool   dark{ false };   // night, outdoors, and the headlight has power
		bool   water{ false };  // water is in the engine, and damage is on
		bool   busy{ false };   // a fight, a menu or a conversation
	};

	struct Teller
	{
		std::uint32_t had{ 0 };         // one bit each: shown, or she has done it herself already. In the co-save
		int           showing{ -1 };
		double        since{ 0.0 };     // when the one showing came
		double        last{ -kApart };  // when the last one came

		bool Had(int a_tip) const { return (had >> a_tip & 1u) != 0; }
		void Known(int a_tip) { had |= 1u << a_tip; }

		// the tip to show now, or -1. a_take: the one showing has to go, its screen is closed
		int Step(const Moment& a_now, double a_time, bool& a_take)
		{
			a_take = false;
			if (showing == kRepair && a_time - since >= kRead) {
				Known(kRepair);
			}
			if (showing >= 0 && a_time - since >= kSeconds[showing]) {
				showing = -1;
			}
			if (showing == kRepair && !a_now.list) {
				a_take = true;
				showing = -1;
			}
			if (showing >= 0) {
				return -1;
			}
			const bool ride = a_now.riding >= kSettle && !a_now.busy && a_time - last >= kApart;
			const int  next = a_now.list && !Had(kRepair) ? kRepair :
			                  ride && !Had(kGetOff)       ? kGetOff :
			                  ride && a_now.water && !Had(kWater) ? kWater :
			                  ride && a_now.dark && !Had(kHeadlight) ? kHeadlight : -1;
			return next;
		}

		void Shown(int a_tip, double a_time)
		{
			showing = a_tip;
			since = last = a_time;
			if (a_tip != kRepair) {
				Known(a_tip);
			}
		}
	};

	extern Teller teller;

	void Update(const Moment& a_now);  // each frame
}
