#include "GameKeys.h"

#include "Platform.h"
#include "RE/B/BSInputDeviceManager.h"
#include "RE/C/ControlMap.h"

namespace GameKeys
{
	namespace
	{
		struct Row
		{
			const char* event;   // the game's name for it
			int         usual;   // its key if the game's list can't be read
			int         keys[4]{};
			int         count{ 0 };
		};

		Row g_rows[kTotal]{ { "Forward", 'W' }, { "Back", 'S' }, { "StrafeLeft", 'A' }, { "StrafeRight", 'D' }, { "Sprint", 0xA0 }, { "Activate", 'E' }, { "Pipboy", 0x09 }, { "Jump", 0x20 } };

		PadButtons g_pad;  // build 191

		// the slot of the controller the game plays with, -1 = none (or switched off in the game)
		int PadSlot()
		{
			const auto devices = RE::BSInputDeviceManager::GetSingleton();
			const auto pad = devices ? devices->GetGamepad() : nullptr;
			return pad && pad->IsConnected() ? pad->deviceID : -1;
		}

		// The game's numbers for the keyboard are Windows' own (0xA0 = left shift); 0xFF is none. For the mouse 0 to 4 are its buttons, the rest the
		// wheel and moving it, which can't be held.
		int FromMouse(int a_button)
		{
			constexpr int kButtons[]{ 0x01, 0x02, 0x04, 0x05, 0x06 };
			return a_button >= 0 && a_button < 5 ? kButtons[a_button] : 0;
		}
	}

	void Learn()
	{
		const auto map = RE::ControlMap::GetSingleton();
		const auto context = map ? map->controlMaps[0] : nullptr;  // main gameplay
		std::string out;
		for (auto& r : g_rows) {
			r.count = 0;
			if (context) {
				const RE::BSFixedString name{ r.event };
				for (const bool mouse : { false, true }) {
					for (const auto& m : context->deviceMappings[mouse ? 1 : 0]) {
						if (m.eventID != name || r.count >= 4) {
							continue;
						}
						const int key = mouse ? FromMouse(m.inputKey) : m.inputKey > 0 && m.inputKey < 0xFF ? m.inputKey : 0;
						if (key) {
							r.keys[r.count++] = key;
						}
					}
				}
			} else {
				r.keys[r.count++] = r.usual;
			}
			out += std::format(" {}", r.event);
			for (int i = 0; i < r.count; ++i) {
				out += std::format("{}0x{:02X}", i ? "," : "=", r.keys[i]);
			}
			if (!r.count) {
				out += "=none";
			}
		}
		REX::INFO("riding keys{}:{}", context ? ", the game's own" : ": THE GAME'S LIST COULDN'T BE READ, the usual ones", out);

		// build 191: and on the controller
		int has[2]{ -1, -1 };
		if (context) {
			for (const auto& m : context->deviceMappings[2]) {
				for (int i = 0; i < 2; ++i) {
					if (has[i] < 0 && m.eventID == RE::BSFixedString{ i ? "Pipboy" : "Activate" }) {
						has[i] = m.inputKey;
					}
				}
			}
		} else {
			has[0] = 0x1000;
			has[1] = 0x2000;
		}
		g_pad = ButtonsFor(has[0], has[1]);
		const int slot = PadSlot(), there = Platform::CountPads();
		REX::INFO("controller: {}, {} connected in all; getting off on {}, the headlight on {}, the hand brake on {} (the game has 0x{:X} on Activate, 0x{:X} on Pipboy)", slot < 0 ? std::string("the game uses none") : std::format("the game's own, in slot {}", slot),
			there, PadButtonName(g_pad.activate), PadButtonName(g_pad.pipboy), PadButtonName(g_pad.handBrake), has[0], has[1]);
	}

	bool Down(Action a_action)
	{
		const auto& r = g_rows[a_action];
		for (int i = 0; i < r.count; ++i) {
			if (Platform::KeyDown(r.keys[i])) {
				return true;
			}
		}
		return false;
	}

	Platform::Pad Pad()
	{
		return Platform::ReadPad(PadSlot());
	}

	bool PadDown(const Platform::Pad& a_pad, Action a_action)
	{
		return (a_pad.buttons & (a_action == kPipboy ? g_pad.pipboy : a_action == kJump ? g_pad.handBrake : a_action == kActivate ? g_pad.activate : 0)) != 0;
	}

	const char* PadButtonName(int a_button)
	{
		switch (a_button) {
		case 0x0001: return "D-pad up";
		case 0x0002: return "D-pad down";
		case 0x0004: return "D-pad left";
		case 0x0008: return "D-pad right";
		case 0x0010: return "Start";
		case 0x0020: return "Back";
		case 0x0040: return "the left stick's click";
		case 0x0080: return "the right stick's click";
		case 0x0100: return "LB";
		case 0x0200: return "RB";
		case 0x1000: return "A";
		case 0x2000: return "B";
		case 0x4000: return "X";
		case 0x8000: return "Y";
		default: return "no button";
		}
	}
}
