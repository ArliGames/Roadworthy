#include "Holotape.h"

#include "Quest.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>

namespace Holotape
{
	namespace
	{
		constexpr auto kFile = "Roadworthy.esp";

		// in there (tools\esp\make_esp.py)
		enum Form : std::uint32_t
		{
			kDamageValue = 0x80A,  // GLOB, 1 = on
			kMenu = 0x80C,          // TERM
			kTape = 0x80D,          // NOTE
			kRecoveryValue = 0x820,  // GLOB, build 133: the hours left until the next recovery, 0 = now; or kIndoors
			kRecoveryMenu = 0x821,   // TERM
			kLookValue = 0x822,      // GLOB, build 137: 1 = weathered
			kCoreValue = 0x823,      // GLOB, build 138: 0 = normal, 1 = low, 2 = none
			kMapValue = 0x824,       // GLOB, build 138: 1 = on the map
			kMeterValue = 0x82B,     // GLOB, build 155: 1 = the core meter is shown
			kIconValue = 0x82C,      // GLOB, build 155: 1 = the damage icon is shown
			kHudMenu = 0x82D,        // TERM, build 155: the two of them
			kRiderValue = 0x832,     // GLOB, build 173: 1 = a companion gets on behind her
			kMountValue = 0x833,     // GLOB, build 179: 1 = getting on is seen as a movement
			kOffValue = 0x834        // GLOB, build 180: 1 = a press of Activate gets her off, 0 = holding it
		};
		// the menu's lines; of 1 and 2, of 7 and 8, of 9 to 11, of 12 and 13, of 15 and 16, of 17 and 18 and of 19 and 20 only the one is shown that says how it is now; picking it goes on to the next. 3 and 4 were the speed boost's (builds 60 to 132)
		enum Line : std::uint16_t
		{
			kDamageIsOn = 1,
			kDamageIsOff = 2,
			kAbout = 5,        // only text
			kOpenRecovery = 6,  // build 133: opens the recovery's menu, where only this line does anything; the others say why not, and how it works
			kLookIsClean = 7,       // build 137
			kLookIsWeathered = 8,
			kCoreIsNormal = 9,  // build 138, in the order they are gone through
			kCoreIsLow = 10,
			kCoreIsNone = 11,
			kMapIsOn = 12,
			kMapIsOff = 13,
			// 14 opens the HUD's menu (build 155)
			kRiderIsOn = 15,  // build 173
			kRiderIsOff = 16,
			kMountIsOn = 17,  // build 179
			kMountIsOff = 18,
			kOffIsHold = 19,  // build 180
			kOffIsPress = 20
		};
		constexpr std::uint16_t kBringIt = 1;
		enum HudLine : std::uint16_t  // build 155: of each two only the one is shown that says how it is now
		{
			kMeterIsOn = 1,
			kMeterIsOff = 2,
			kIconIsOn = 3,
			kIconIsOff = 4
		};
		constexpr float         kIndoors = 25.0f;
		std::atomic<const void*> theTape{ nullptr };  // build 170: the tape's record, to compare with; records stay where they are for the whole run of the game
		// in the co-save; only ever add at the end
		enum Bit : std::uint32_t
		{
			kDamageOff = 1 << 0,
			// 1 << 1 was the speed boost's, builds 60 to 132
			kGiven = 1 << 2,
			kWeathered = 1 << 3,  // build 137
			kCoreLow = 1 << 4,    // build 138; neither of the two = normal
			kCoreNone = 1 << 5,
			kMapOff = 1 << 6,   // build 138
			kMeterOff = 1 << 7, // build 155
			kIconOff = 1 << 8,
			kRiderOff = 1 << 9, // build 173
			kMountOff = 1 << 10, // build 179
			kOffPress = 1 << 11  // build 180
		};
		constexpr std::uint32_t kAll = kDamageOff | kGiven | kWeathered | kCoreLow | kCoreNone | kMapOff | kMeterOff | kIconOff | kRiderOff | kMountOff | kOffPress;

		std::atomic<std::uint32_t> state{ 0 };  // the menu runs on the interface's thread, the bike on the main one
		std::atomic<bool>          recovery{ false };
		std::atomic<float>         recoveredAt{ -1.0f };  // the game's days passed at the last recovery; below 0 = none yet

		// T has to be the form's own class: the lookup compares types, so asking for a plain TESForm never finds anything (build 60)
		template <class T>
		T* Find(Form a_form)
		{
			const auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<T>(a_form, kFile) : nullptr;
		}

		// the menu shows the line that fits this
		void ShowState()
		{
			const auto now = state.load();
			if (const auto value = Find<RE::TESGlobal>(kDamageValue)) {
				value->value = now & kDamageOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kLookValue)) {
				value->value = now & kWeathered ? 1.0f : 0.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kCoreValue)) {
				value->value = now & kCoreNone ? 2.0f : now & kCoreLow ? 1.0f : 0.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kMapValue)) {
				value->value = now & kMapOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kMeterValue)) {
				value->value = now & kMeterOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kIconValue)) {
				value->value = now & kIconOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kRiderValue)) {
				value->value = now & kRiderOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kMountValue)) {
				value->value = now & kMountOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kOffValue)) {
				value->value = now & kOffPress ? 1.0f : 0.0f;
			}
		}

		// What the game sends when a line of any terminal or holotape is picked (52B7B0, ID 2201552), before it draws the list again.
		struct LineRun
		{
			void*              callback;  // 00, the menu waits until nobody holds on to it any more
			RE::TESObjectREFR* terminal;  // 08, none in the Pip-Boy
			std::uint32_t      menu;      // 10, the terminal's FormID
			std::uint16_t      line;      // 14
		};
		static_assert(sizeof(LineRun) == 0x18);

		class LineSink final : public RE::BSTEventSink<LineRun>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const LineRun& a_event, RE::BSTEventSource<LineRun>*) override
			{
				Quest::TerminalLine(a_event.menu, a_event.line);  // build 122: the mechanic's tape
				const auto menu = Find<RE::BGSTerminal>(kMenu);
				if (menu && a_event.menu == menu->GetFormID()) {
					switch (a_event.line) {
					case kDamageIsOn:
						state |= kDamageOff;
						break;
					case kDamageIsOff:
						state &= ~kDamageOff;
						break;
					case kLookIsClean:
						state |= kWeathered;
						break;
					case kLookIsWeathered:
						state &= ~kWeathered;
						break;
					case kCoreIsNormal:
						state |= kCoreLow;
						break;
					case kCoreIsLow:
						state = (state.load() & ~kCoreLow) | kCoreNone;
						break;
					case kCoreIsNone:
						state &= ~(kCoreLow | kCoreNone);
						break;
					case kMapIsOn:
						state |= kMapOff;
						break;
					case kMapIsOff:
						state &= ~kMapOff;
						break;
					case kRiderIsOn:
						state |= kRiderOff;
						break;
					case kRiderIsOff:
						state &= ~kRiderOff;
						break;
					case kMountIsOn:
						state |= kMountOff;
						break;
					case kMountIsOff:
						state &= ~kMountOff;
						break;
					case kOffIsHold:
						state |= kOffPress;
						break;
					case kOffIsPress:
						state &= ~kOffPress;
						break;
					default:
						return RE::BSEventNotifyControl::kContinue;
					}
					ShowState();
					REX::INFO("holotape: line {} picked; {}", a_event.line, Described());
				}
				const auto hud = Find<RE::BGSTerminal>(kHudMenu);
				if (hud && a_event.menu == hud->GetFormID() && a_event.line >= kMeterIsOn && a_event.line <= kIconIsOff) {
					switch (a_event.line) {
					case kMeterIsOn:
						state |= kMeterOff;
						break;
					case kMeterIsOff:
						state &= ~kMeterOff;
						break;
					case kIconIsOn:
						state |= kIconOff;
						break;
					case kIconIsOff:
						state &= ~kIconOff;
						break;
					}
					ShowState();
					REX::INFO("holotape: line {} of the HUD's menu picked; {}", a_event.line, Described());
				}
				const auto bring = Find<RE::BGSTerminal>(kRecoveryMenu);
				if (bring && a_event.menu == bring->GetFormID()) {
					if (a_event.line == kBringIt) {
						recovery = true;
					}
					REX::INFO("holotape: line {} of the recovery's menu picked{}", a_event.line, a_event.line == kBringIt ? ": the motorcycle is to come" : "");
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	bool Damage() { return !(state.load() & kDamageOff); }
	bool Weathered() { return (state.load() & kWeathered) != 0; }
	bool OnMap() { return !(state.load() & kMapOff); }
	bool CoreMeter() { return !(state.load() & kMeterOff); }
	bool DamageIcon() { return !(state.load() & kIconOff); }
	bool CompanionRides() { return !(state.load() & kRiderOff); }
	bool MountAnimations() { return !(state.load() & kMountOff); }
	bool GetsOffOnPress() { return (state.load() & kOffPress) != 0; }

	float CoreUse()
	{
		const auto now = state.load();
		return now & kCoreNone ? 0.0f : now & kCoreLow ? 0.5f : 1.0f;
	}

	std::string Described()
	{
		const float use = CoreUse();
		return std::format("damage and wear {}, look {}, core use {}, map marker {}, core meter {}, damage icon {}, companion riding {}, mounting animations {}, getting off by {}", Damage() ? "on" : "off", Weathered() ? "weathered" : "clean", use == 0.0f ? "none" : use < 1.0f ? "low" : "normal", OnMap() ? "on" : "off", CoreMeter() ? "on" : "off", DamageIcon() ? "on" : "off", CompanionRides() ? "on" : "off", MountAnimations() ? "on" : "off", GetsOffOnPress() ? "a press" : "holding");
	}

	int HoursLeft(float a_days)
	{
		const float at = recoveredAt.load();
		const float hours = (a_days - at) * 24.0f;
		if (at < 0.0f || hours < 0.0f || hours >= static_cast<float>(kRecoveryHours)) {  // below 0: the game's days can't go back, so the count isn't one of this game
			return 0;
		}
		return std::clamp(static_cast<int>(std::ceil(static_cast<float>(kRecoveryHours) - hours)), 1, kRecoveryHours);
	}

	void Tell(float a_days, bool a_indoors)
	{
		const int   left = HoursLeft(a_days);
		const float shown = left ? static_cast<float>(left) : a_indoors ? kIndoors : 0.0f;
		if (const auto value = Find<RE::TESGlobal>(kRecoveryValue); value && value->value != shown) {
			value->value = shown;
		}
	}

	void Recovered(float a_days) { recoveredAt = a_days; }

	void Register()
	{
		static LineSink sink;
		static bool     done = false;
		if (done) {
			return;
		}
		done = true;
		const auto menu = Find<RE::BGSTerminal>(kMenu);
		if (!menu || !Find<RE::BGSNote>(kTape) || !Find<RE::TESGlobal>(kDamageValue) || !Find<RE::BGSTerminal>(kRecoveryMenu) || !Find<RE::TESGlobal>(kRecoveryValue) || !Find<RE::TESGlobal>(kLookValue) || !Find<RE::TESGlobal>(kCoreValue) || !Find<RE::TESGlobal>(kMapValue) || !Find<RE::TESGlobal>(kRiderValue) || !Find<RE::TESGlobal>(kMountValue) || !Find<RE::TESGlobal>(kOffValue)) {
			REX::WARN("holotape: not in {} (an older one?); its settings stay as they come", kFile);
			return;
		}
		theTape = Find<RE::BGSNote>(kTape);  // build 170
		using Source = RE::BSTEventSource<LineRun>;
		static REL::Relocation<Source* (*)()> source{ REL::ID(2201884) };
		source()->RegisterSink(&sink);
		ShowState();
		REX::INFO("holotape: listening for its menu, terminal {:08X}", menu->GetFormID());
	}

	// Build 169: whenever she hasn't got it. Up to build 168 it was given once ever, so a lost one never came back (Arli's survival playthrough,
	// where the console can't bring it back either).
	void GiveIfMissing()
	{
		const auto pc = RE::PlayerCharacter::GetSingleton();
		const auto tape = Find<RE::BGSNote>(kTape);
		if (!pc || !tape || pc->GetInventoryObjectCount(tape) > 0) {
			return;
		}
		const bool again = (state.fetch_or(kGiven) & kGiven) != 0;
		pc->AddObjectToContainer(tape, nullptr, 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);  // with the game's own "added" message
		REX::INFO("holotape: given to her ({:08X}){}", tape->GetFormID(), again ? " again: she had it before and hasn't got it any more" : "");
	}

	// Build 170: a second one (the old one found again after she was given another) is not kept: she can get rid of it.
	bool Keeps(const void* a_thing, std::uint32_t a_count)
	{
		const void* tape = theTape.load(std::memory_order_relaxed);
		return tape && a_thing == tape && a_count <= 1;
	}

	bool TakeRecovery() { return recovery.exchange(false); }

	std::uint32_t Saved() { return state.load(); }
	float         SavedRecovery() { return recoveredAt.load(); }
	void          RestoreRecovery(float a_days) { recoveredAt = std::isfinite(a_days) ? a_days : -1.0f; }

	void Restore(std::uint32_t a_saved)
	{
		state = a_saved & kAll;
		recovery = false;
		ShowState();
	}
}
