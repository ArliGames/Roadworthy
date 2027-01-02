#include "Holotape.h"

#include "Distance.h"
#include "Rumble.h"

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
			kMenu = 0x80C,          // TERM, its main page: since build 228 the distance, and three lines that open the settings, the guide and the recovery
			kSettingsMenu = 0x844,  // TERM, build 228: the settings, up to 227 in the main one
			kTape = 0x80D,          // NOTE
			kRecoveryValue = 0x820,  // GLOB, build 133: the hours left until the next recovery, 0 = now; or kIndoors
			kRecoveryMenu = 0x821,   // TERM
			kLookValue = 0x822,      // GLOB, build 137: 1 = weathered
			kCoreValue = 0x823,      // GLOB, build 138: 0 = normal, 1 = low, 2 = none
			kMapValue = 0x824,       // GLOB, build 138: 1 = on the map
			kMeterValue = 0x82B,     // GLOB, build 155: 1 = the core meter is shown
			kIconValue = 0x82C,      // GLOB, build 155: 1 = the damage icon is shown
			kHudMenu = 0x82D,        // TERM, build 155: the two of them, and the map marker since build 210
			kRiderValue = 0x832,     // GLOB, build 173: 1 = a companion gets on behind her
			kMountValue = 0x833,     // GLOB, build 179: 1 = getting on is seen as a movement
			kOffValue = 0x834,       // GLOB, build 180: 1 = a press of Activate gets her off, 0 = holding it
			kFlameValue = 0x83C,     // GLOB, build 189: 1 = the flame out of the tail is there
			kRumbleValue = 0x83F,    // GLOB, build 198: how the controller shakes with the bike: 1 = normal, 2 = low (build 199), 0 = off
			kEngineValue = 0x840,    // GLOB, build 210: 1 = the engine is louder
			kOnOffMenu = 0x842,      // TERM, build 211: "Getting On and Off": the mounting animations and how she gets off
			kEveryValue = 0x843,     // GLOB, build 225: the hours from one recovery to the next, for the menu's Info
			kCameraValue = 0x849,    // GLOB, build 247: the riding camera: 0 = free, 1 = follow, 2 = steer
			kHadValue = 0x83E        // GLOB, build 194: 1 = she has been given the tape: its recipe (83D) is offered at the chemistry station
		};
		// the settings' lines; of 1 and 2, of 7 and 8, of 9 to 11, of 15 and 16, of 21 and 22, of 25 to 27, of 28 and 29 and of 35 to 37 only the one is shown that says how it is now; picking it goes on to the next. 3 and 4 were the speed boost's (builds 60 to 132)
		enum Line : std::uint16_t
		{
			kDamageIsOn = 1,
			kDamageIsOff = 2,
			// 5 was a text, builds 60 to 227: it's in the guide now. 6 opens the recovery's menu, from the main page
			kLookIsClean = 7,       // build 137
			kLookIsWeathered = 8,
			kCoreIsNormal = 9,  // build 138, in the order they are gone through
			kCoreIsLow = 10,
			kCoreIsNone = 11,
			// 12 and 13 were the map marker's, builds 138 to 209: it's in the HUD's menu now
			// 14 opens the HUD's menu (build 155)
			kRiderIsOn = 15,  // build 173
			kRiderIsOff = 16,
			// 17 to 20 were the mounting animations' and getting off's, builds 179 to 210: they have a menu of their own now
			kFlameIsOn = 21,  // build 189
			kFlameIsOff = 22,
			kRumbleIsNormal = 25,  // build 198; in the order they are gone through: 25, 27, 26
			kRumbleIsOff = 26,
			kRumbleIsLow = 27,      // build 199
			kEngineIsNormal = 28,  // build 210
			kEngineIsLoud = 29,
			kCameraIsFree = 35,    // build 247, in the order they are gone through; 33 and 34 are the main page's
			kCameraIsFollow = 36,
			kCameraIsSteer = 37,
			// 30 opens the menu "Getting On and Off" (build 211); 31 and 32 were "Enemies Hear the Engine", builds 211 to 216
			// 23 and 24, build 194: on Survival in place of 1 and 2 and of 9 to 11; they only bring a text
		};
		constexpr std::uint16_t kBringIt = 1;
		enum HudLine : std::uint16_t  // build 155: of each two only the one is shown that says how it is now
		{
			kMeterIsOn = 1,
			kMeterIsOff = 2,
			kIconIsOn = 3,
			kIconIsOff = 4,
			// 5 was a text, builds 155 to 167
			kMapIsOn = 6,  // build 210 (Arli), before in the main menu
			kMapIsOff = 7
		};
		enum OnOffLine : std::uint16_t  // build 211: the same way
		{
			kMountIsOn = 1,
			kMountIsOff = 2,
			kOffIsHold = 3,
			kOffIsPress = 4
		};
		constexpr float         kIndoors = 25.0f;
		constexpr float         kDamageLocked = 2.0f, kCoreLocked = 3.0f;  // build 194: what the two values are on Survival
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
			kOffPress = 1 << 11, // build 180
			kFlameOff = 1 << 12, // build 189
			kRumbleOff = 1 << 13, // build 198; neither of the two = normal
			kRumbleLow = 1 << 14, // build 199
			kEngineLoud = 1 << 15, // build 210
			// 1 << 16 was "Enemies Hear the Engine: OFF", builds 211 to 216: not looked at any more, and not to be used again
			kCameraFollow = 1 << 17, // build 247; neither of the two = free
			kCameraSteer = 1 << 18,
		};
		constexpr std::uint32_t kAll = kDamageOff | kGiven | kWeathered | kCoreLow | kCoreNone | kMapOff | kMeterOff | kIconOff | kRiderOff | kMountOff | kOffPress | kFlameOff | kRumbleOff | kRumbleLow | kEngineLoud | kCameraFollow | kCameraSteer;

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

		// Build 194 (Arli: "disable the 'cheaty' options if you are playing in Survival"): the game's own question; 6 is Survival, 5 the hidden one before it
		bool Survival()
		{
			const auto pc = RE::PlayerCharacter::GetSingleton();
			return pc && pc->GetDifficultyLevel() == RE::DifficultyLevel::kTrueSurvival;
		}

		// the menu shows the line that fits this
		void ShowState()
		{
			const auto now = state.load();
			const bool survival = Survival();
			if (const auto value = Find<RE::TESGlobal>(kDamageValue)) {
				value->value = survival ? kDamageLocked : now & kDamageOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kLookValue)) {
				value->value = now & kWeathered ? 1.0f : 0.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kCoreValue)) {
				value->value = survival ? kCoreLocked : now & kCoreNone ? 2.0f : now & kCoreLow ? 1.0f : 0.0f;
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
			if (const auto value = Find<RE::TESGlobal>(kFlameValue)) {
				value->value = now & kFlameOff ? 0.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kRumbleValue)) {
				value->value = now & kRumbleOff ? 0.0f : now & kRumbleLow ? 2.0f : 1.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kEngineValue)) {
				value->value = now & kEngineLoud ? 1.0f : 0.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kCameraValue)) {
				value->value = now & kCameraSteer ? 2.0f : now & kCameraFollow ? 1.0f : 0.0f;
			}
			if (const auto value = Find<RE::TESGlobal>(kHadValue)) {
				value->value = now & kGiven ? 1.0f : 0.0f;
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
				const auto settings = Find<RE::BGSTerminal>(kSettingsMenu);
				if (settings && a_event.menu == settings->GetFormID()) {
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
					case kRiderIsOn:
						state |= kRiderOff;
						break;
					case kRiderIsOff:
						state &= ~kRiderOff;
						break;
					case kFlameIsOn:
						state |= kFlameOff;
						break;
					case kFlameIsOff:
						state &= ~kFlameOff;
						break;
					case kRumbleIsNormal:
						state |= kRumbleLow;
						break;
					case kRumbleIsLow:
						state = (state.load() & ~kRumbleLow) | kRumbleOff;
						break;
					case kRumbleIsOff:
						state &= ~(kRumbleOff | kRumbleLow);
						break;
					case kEngineIsNormal:
						state |= kEngineLoud;
						break;
					case kEngineIsLoud:
						state &= ~kEngineLoud;
						break;
					case kCameraIsFree:
						state |= kCameraFollow;
						break;
					case kCameraIsFollow:
						state = (state.load() & ~kCameraFollow) | kCameraSteer;
						break;
					case kCameraIsSteer:
						state &= ~(kCameraFollow | kCameraSteer);
						break;
					default:
						return RE::BSEventNotifyControl::kContinue;
					}
					ShowState();
					REX::INFO("holotape: line {} picked; {}", a_event.line, Described());
				}
				const auto hud = Find<RE::BGSTerminal>(kHudMenu);
				if (hud && a_event.menu == hud->GetFormID() && a_event.line >= kMeterIsOn && a_event.line <= kMapIsOff) {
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
					case kMapIsOn:
						state |= kMapOff;
						break;
					case kMapIsOff:
						state &= ~kMapOff;
						break;
					}
					ShowState();
					REX::INFO("holotape: line {} of the HUD's menu picked; {}", a_event.line, Described());
				}
				const auto onOff = Find<RE::BGSTerminal>(kOnOffMenu);
				if (onOff && a_event.menu == onOff->GetFormID() && a_event.line >= kMountIsOn && a_event.line <= kOffIsPress) {
					switch (a_event.line) {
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
					}
					ShowState();
					REX::INFO("holotape: line {} of the menu for getting on and off picked; {}", a_event.line, Described());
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

	// build 194: on Survival as they come, whatever is set; that stays in the save and holds again on another difficulty
	bool Damage() { return !(state.load() & kDamageOff) || Survival(); }
	bool Weathered() { return (state.load() & kWeathered) != 0; }
	bool OnMap() { return !(state.load() & kMapOff); }
	bool CoreMeter() { return !(state.load() & kMeterOff); }
	bool DamageIcon() { return !(state.load() & kIconOff); }
	bool CompanionRides() { return !(state.load() & kRiderOff); }
	bool MountAnimations() { return !(state.load() & kMountOff); }
	bool GetsOffOnPress() { return (state.load() & kOffPress) != 0; }
	bool ExhaustFlame() { return !(state.load() & kFlameOff); }
	bool LoudEngine() { return (state.load() & kEngineLoud) != 0; }
	RideCamera::Mode RidingCamera()
	{
		const auto now = state.load();
		return now & kCameraSteer ? RideCamera::Mode::kSteer : now & kCameraFollow ? RideCamera::Mode::kFollow : RideCamera::Mode::kFree;
	}
	float ControllerRumble()
	{
		const auto now = state.load();
		return now & kRumbleOff ? 0.0f : now & kRumbleLow ? Rumble::kLow : Rumble::kNormal;
	}

	float CoreUse()
	{
		const auto now = state.load();
		return Survival() ? 1.0f : now & kCoreNone ? 0.0f : now & kCoreLow ? 0.5f : 1.0f;
	}

	std::string Described()
	{
		const float use = CoreUse();
		return std::format("damage and wear {}, look {}, core use {}, map marker {}, core meter {}, damage icon {}, companion riding {}, mounting animations {}, getting off by {}, exhaust flame {}, controller rumble {}, engine sound {}, riding camera {}{}", Damage() ? "on" : "off", Weathered() ? "weathered" : "clean", use == 0.0f ? "none" : use < 1.0f ? "low" : "normal", OnMap() ? "on" : "off", CoreMeter() ? "on" : "off", DamageIcon() ? "on" : "off", CompanionRides() ? "on" : "off", MountAnimations() ? "on" : "off", GetsOffOnPress() ? "a press" : "holding", ExhaustFlame() ? "on" : "off", !ControllerRumble() ? "off" : ControllerRumble() < Rumble::kNormal ? "low" : "normal", LoudEngine() ? "loud" : "normal", RidingCamera() == RideCamera::Mode::kSteer ? "steer" : RidingCamera() == RideCamera::Mode::kFollow ? "follow" : "free", Survival() ? "; on Survival: damage and core use as they come" : "");
	}

	int HoursLeft(float a_days)
	{
		const float at = recoveredAt.load();
		const float hours = (a_days - at) * 24.0f;
		const int   every = Distance::RecoveryHours(Survival());  // build 246: asked each time, as the difficulty can change
		if (at < 0.0f || hours < 0.0f || hours >= static_cast<float>(every)) {  // below 0: the game's days can't go back, so the count isn't one of this game
			return 0;
		}
		return std::clamp(static_cast<int>(std::ceil(static_cast<float>(every) - hours)), 1, every);
	}

	void Tell(float a_days, bool a_indoors)
	{
		const int   left = HoursLeft(a_days);
		const float shown = left ? static_cast<float>(left) : a_indoors ? kIndoors : 0.0f;
		if (const auto value = Find<RE::TESGlobal>(kRecoveryValue); value && value->value != shown) {
			value->value = shown;
		}
		const float every = static_cast<float>(Distance::RecoveryHours(Survival()));
		if (const auto value = Find<RE::TESGlobal>(kEveryValue); value && value->value != every) {  // build 225
			value->value = every;
		}
		// Build 228 (Arli): the distance on the main page, in tenths of a mile, never more than she has ridden. The game reads a menu's text from its record each time it draws the page (B0DF20,
		// ID 2224620) and fills in numbers only for a running quest, so the text itself is ours to change: in memory only, a save keeps nothing of it. The empty line keeps it clear of the lines below.
		static int told = -1;
		const int  tenths = static_cast<int>(std::min(Distance::Miles() * 10.0, 9999999.0));
		if (const auto menu = tenths != told ? Find<RE::BGSTerminal>(kMenu) : nullptr; menu && !menu->bodyTextItems.empty()) {
			told = tenths;
			static auto& before = *new RE::BGSLocalizedString;  // the last text stays whole, should another mod keep the game running while the page is being drawn
			before = menu->bodyTextItems[0].itemText;
			menu->bodyTextItems[0].itemText = std::format("Distance Traveled: {}.{} Miles\r\n ", tenths / 10, tenths % 10);
		}
		// build 194: the difficulty can be changed at any time, and another save can have another one
		if (const auto value = Find<RE::TESGlobal>(kDamageValue); value && (value->value == kDamageLocked) != Survival()) {
			ShowState();
			REX::INFO("holotape: {}; {}", Survival() ? "on Survival" : "not on Survival any more", Described());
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
		if (!menu || !Find<RE::BGSNote>(kTape) || !Find<RE::TESGlobal>(kDamageValue) || !Find<RE::BGSTerminal>(kRecoveryMenu) || !Find<RE::BGSTerminal>(kSettingsMenu) || !Find<RE::BGSTerminal>(kOnOffMenu) || !Find<RE::TESGlobal>(kRecoveryValue) || !Find<RE::TESGlobal>(kHadValue) || !Find<RE::TESGlobal>(kLookValue) || !Find<RE::TESGlobal>(kCoreValue) || !Find<RE::TESGlobal>(kMapValue) || !Find<RE::TESGlobal>(kRiderValue) || !Find<RE::TESGlobal>(kMountValue) || !Find<RE::TESGlobal>(kOffValue)) {
			REX::WARN("holotape: not in {} (an older one?); its settings stay as they come", kFile);
			return;
		}
		using Source = RE::BSTEventSource<LineRun>;
		static REL::Relocation<Source* (*)()> source{ REL::ID(2201884) };
		source()->RegisterSink(&sink);
		ShowState();
		REX::INFO("holotape: listening for its menu, terminal {:08X}; {} for the distance on it", menu->GetFormID(), menu->bodyTextItems.empty() ? "no text" : "a text");
	}

	// Once, as up to build 168. Builds 169 to 193 gave it again whenever she got on without it and kept her from putting it away, as a lost one couldn't be had again
	// (Arli's Survival playthrough, no console there); since build 194 it's an ordinary holotape, and a new one can be made at a chemistry station.
	void GiveOnce()
	{
		const auto pc = RE::PlayerCharacter::GetSingleton();
		const auto tape = Find<RE::BGSNote>(kTape);
		if (!pc || !tape || (state.fetch_or(kGiven) & kGiven)) {
			return;
		}
		ShowState();  // its recipe is offered from now on
		if (pc->GetInventoryObjectCount(tape) > 0) {
			return;
		}
		pc->AddObjectToContainer(tape, nullptr, 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);  // with the game's own "added" message
		REX::INFO("holotape: given to her ({:08X})", tape->GetFormID());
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
