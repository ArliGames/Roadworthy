#include "Junk.h"

#include <format>

namespace Junk
{
	namespace
	{
		RE::BGSComponent* ComponentForm(std::size_t a_which) { return RE::TESForm::GetFormByID<RE::BGSComponent>(BikeLook::kComponentForms[a_which]); }

		// how much of that is loose scrap: what junk becomes when it is broken up
		int LooseOf(RE::TESObjectREFR* a_from, std::size_t a_which)
		{
			const auto component = ComponentForm(a_which);
			const auto scrap = component && component->scrapItem ? a_from->GetInventoryObjectCount(component->scrapItem) : 0;
			return std::min(static_cast<int>(scrap), CountOf(a_from, a_which));
		}

		// Takes a number of a component out of the junk somebody carries or a container holds: loose scrap first, then junk, and what
		// else was in that junk comes back there as scrap. This is what the game's script function ObjectReference.RemoveComponents does,
		// called directly; the script function itself would only do it some time later.
		void Take(RE::TESObjectREFR* a_from, std::size_t a_which, int a_count)
		{
			struct Call  // the game's RemoveComponentFunctor
			{
				const void*                    vtable{ nullptr };
				std::uint32_t                  refs{ 0 };       // 08
				std::uint32_t                  stack{ 0 };      // 0C
				RE::BSScript::IVirtualMachine* vm{ nullptr };   // 10  for its error messages
				RE::ObjectRefHandle            from;            // 18  who or what has it
				std::uint32_t                  component{ 0 };  // 1C  form ID
				std::uint32_t                  count{ 0 };      // 20
				bool                           silent{ true };  // 24
			};
			static_assert(sizeof(Call) == 0x28 && offsetof(Call, stack) == 0x0C && offsetof(Call, vm) == 0x10 && offsetof(Call, from) == 0x18 &&
			              offsetof(Call, component) == 0x1C && offsetof(Call, count) == 0x20 && offsetof(Call, silent) == 0x24);
			using run_t = void* (*)(Call*, void*);
			static REL::Relocation<run_t> run{ REL::ID(2253320) };
			const auto                    game = RE::GameVM::GetSingleton();
			const auto                    vm = game ? game->GetVM() : nullptr;
			if (!vm) {
				return;
			}
			Call call;
			call.vm = vm.get();
			call.from = a_from->GetHandle();
			call.component = BikeLook::kComponentForms[a_which];
			call.count = static_cast<std::uint32_t>(a_count);
			alignas(8) std::byte result[0x10]{};  // a script value; always "nothing"
			run(&call, result);
		}
	}

	// What a workbench does when its menu opens (B28540), with the bike in place of the bench. Nothing is remembered: it is looked up
	// when the list opens and again when something is paid.
	std::vector<Ref> Storages(RE::TESObjectREFR* a_bike)
	{
		using blocked_t = bool (*)(RE::TESObjectREFR*);
		using storage_t = void (*)(RE::TESObjectREFR*, Ref&);
		using connected_t = void (*)(RE::BSScrapArray<Ref>&, RE::BGSLocation*, bool);
		using upward_t = RE::BGSLocation* (*)(RE::BGSLocation*, RE::BGSKeyword*);
		using ready_t = bool (*)(RE::TESObjectREFR*);
		static REL::Relocation<blocked_t>   blocked{ REL::ID(2201146) };    // the game's check before its building mode: not her settlement (WorkshopScript keeps it so)
		static REL::Relocation<storage_t>   storage{ REL::ID(2195187) };    // where a settlement's workbench keeps its things
		static REL::Relocation<connected_t> connected{ REL::ID(2195029) };  // those of the settlements at the other ends of its supply lines; true = without her
		static REL::Relocation<upward_t>    upward{ REL::ID(2199627) };     // the location itself or the first one around it that has the keyword
		static REL::Relocation<ready_t>     ready{ REL::ID(2200952) };      // a container nobody has opened yet gets its contents

		std::vector<Ref> out;
		// the nearest workshop whose building area the bike is in
		const auto workshop = a_bike ? RE::Workshop::FindNearestValidWorkshop(*a_bike) : nullptr;
		if (!workshop || blocked(workshop)) {
			return out;
		}
		const auto add = [&](const Ref& a_ref) {
			if (a_ref && !std::ranges::contains(out, a_ref) && ready(a_ref.get())) {
				out.push_back(a_ref);
			}
		};
		Ref own;
		storage(workshop, own);
		add(own);
		const auto here = workshop->GetCurrentLocation();
		const auto settlement = here ? upward(here, RE::TESForm::GetFormByID<RE::BGSKeyword>(0x000234F1)) : nullptr;  // LocTypeWorkshop
		if (settlement) {
			RE::BSScrapArray<Ref> others;
			connected(others, settlement, true);
			for (const auto& other : others) {
				add(other);
			}
		}
		return out;
	}

	// The game's own chooser (42CB10) is asked for more than anybody has and says what is missing. It is the function that picks the
	// junk when components are removed, so the number on the screen and what is there to be taken are the same: loose scrap and junk,
	// no quest items.
	int CountOf(RE::TESObjectREFR* a_from, std::size_t a_which)
	{
		using choose_t = bool (*)(RE::BGSInventoryList*, RE::TESForm*, std::uint32_t, void*, std::uint32_t*, const void*);
		static REL::Relocation<choose_t> choose{ REL::ID(2197338) };
		constexpr std::uint32_t          all = 1'000'000;
		const auto                       form = ComponentForm(a_which);
		if (!form || !a_from->inventoryList) {
			return 0;
		}
		std::uint32_t missing = 0;
		return static_cast<int>(choose(a_from->inventoryList, form, all, nullptr, &missing, nullptr) ? all : all - missing);
	}

	std::string Pay(std::span<const Ref> a_storages, RE::PlayerCharacter* a_player, std::span<const BikeLook::Need> a_price)
	{
		const auto  place = [&](std::size_t a_i) { return a_i < a_storages.size() ? a_storages[a_i].get() : a_player; };
		std::string out;
		for (const auto& need : a_price) {
			int        hers = 0;
			const auto missing = Share(
				a_storages.size() + 1, need.count, [&](std::size_t i) { return LooseOf(place(i), need.what); }, [&](std::size_t i) { return CountOf(place(i), need.what); },
				[&](std::size_t i, int n) {
					Take(place(i), need.what, n);
					hers += i == a_storages.size() ? n : 0;
				});
			if (!a_storages.empty()) {
				const auto component = ComponentForm(need.what);
				out += std::format("{} {} {}", out.empty() ? "; hers of that:" : ",", component ? RE::TESFullName::GetFullName(*component) : "?", hers);
			}
			if (missing) {
				REX::WARN("junk: {} of component {:08X} couldn't be taken", missing, BikeLook::kComponentForms[need.what]);
			}
		}
		return out;
	}
}
