#include "GameKeys.h"

#include "Platform.h"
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

		Row g_rows[kTotal]{ { "Forward", 'W' }, { "Back", 'S' }, { "StrafeLeft", 'A' }, { "StrafeRight", 'D' }, { "Sprint", 0xA0 }, { "Activate", 'E' }, { "Pipboy", 0x09 } };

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
}
