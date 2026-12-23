#include "Tips.h"

#include "Platform.h"

#include "RE/B/BGSMessage.h"
#include "RE/T/TESDataHandler.h"

#include <format>

// How the game does it (Message.ShowAsHelpMessage, 1115540): its list of help messages (HelpMessageManager) takes a message, a name of its own for it, how
// long it shows, how many times, and where: "NoMenu", or only while one menu is open. It shows them one after another in the HUD's tutorial box, with one of the
// HUD's Vault Boys picked at random, and the names of buttons in square brackets turned into the player's. One that has been shown takes itself off the list
// (104C470), so nothing of it stays in a save; made while one shows, a save has that one, as with the game's own. Our messages are in Roadworthy.esp.
// The name must not be a button's event: pressing that button would end the tip (104CDE0).
namespace Tips
{
	Teller teller;

	namespace
	{
		struct Row
		{
			std::uint32_t form;
			const char*   name;
			const char*   where;
		};
		constexpr Row kRows[kTotal]{
			{ 0x827, "MC_TipGetOff", "NoMenu" },
			{ 0x828, "MC_TipRepair", "RoadworthyModifyMenu" },
			{ 0x829, "MC_TipHeadlight", "NoMenu" },
			{ 0x82A, "MC_TipWater", "NoMenu" },
		};

		void* Manager()
		{
			static const REL::Relocation<void**> manager{ REL::ID(4799277) };
			return *manager;
		}

		// the game's own setting for its tutorials (bShowTutorials): off, ours don't come either, and don't count as seen
		bool Wanted()
		{
			static const REL::Relocation<std::uintptr_t> setting{ REL::ID(2665164) };
			return *reinterpret_cast<const bool*>(setting.address() + 8);
		}

		bool Show(int a_tip)
		{
			const auto& row = kRows[a_tip];
			const auto  dh = RE::TESDataHandler::GetSingleton();
			const auto  form = dh ? dh->LookupForm(row.form, "Roadworthy.esp") : nullptr;
			const auto  message = form && form->GetFormType() == RE::ENUM_FORM_ID::kMESG ? static_cast<RE::BGSMessage*>(form) : nullptr;
			if (!message || !Manager()) {
				static bool said = false;
				if (!said) {
					said = true;
					REX::WARN("tips: {} isn't in Roadworthy.esp (an older one?), no tips", row.name);
				}
				return false;
			}
			using Add = void (*)(void*, RE::BGSMessage*, const RE::BSFixedString&, float, float, std::int32_t, const RE::BSFixedString&, std::int32_t);
			static const REL::Relocation<Add> add{ REL::ID(2248805) };
			const RE::BSFixedString name{ row.name }, where{ row.where };
			add(Manager(), message, name, static_cast<float>(kSeconds[a_tip]), 0.0f, 1, where, 0);
			REX::INFO("tip: {} ({:.0f} s, {})", row.name, kSeconds[a_tip], row.where);
			return true;
		}

		void Take(int a_tip)
		{
			using Remove = void (*)(void*, const RE::BSFixedString&);
			static const REL::Relocation<Remove> remove{ REL::ID(2248806) };
			if (Manager()) {
				const RE::BSFixedString name{ kRows[a_tip].name };
				remove(Manager(), name);
				REX::INFO("tip: {} taken away, its screen closed", kRows[a_tip].name);
			}
		}
	}

	void Update(const Moment& a_now)
	{
		static bool off = false;
		if (off) {
			return;
		}
		const double time = Platform::NowSeconds();
		const int    was = teller.showing;
		bool         take = false;
		const int    next = teller.Step(a_now, time, take);
		if (take) {
			Take(was);
		}
		if (next >= 0 && Wanted()) {
			if (Show(next)) {
				teller.Shown(next, time);
			} else {
				off = true;
			}
		}
	}
}
