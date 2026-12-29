#include "RidePerks.h"

#include "Distance.h"

namespace RidePerks
{
	namespace
	{
		using UpdateDataFn = void (*)(RE::PipboyPerksMenu*);
		UpdateDataFn g_original{ nullptr };

		// PerksTab (Pipboy_StatsPage.swf) loads SWFFile when clipName isn't 0, and has the game play the sound of the perk with that number each time the picture's
		// main movie is at its first frame (AED600: a number that is no perk plays nothing). So the picture has its frames in the main movie (tools\quest\perk_swf.py).
		constexpr std::uint32_t kNoPerk = 0xFFFFFFFE;
		constexpr const char*   kPicture = "Components\\Quest Vault Boys\\Roadworthy\\Motorcycle_Perk.swf";

		// One entry as the game makes its own (AE8720): clipName, SWFFile, rank, maxRank, text, available (there is a next rank to take), descriptions (one for each rank)
		bool Add(Scaleform::GFx::Value& a_list, const Distance::Kind& a_perk)
		{
			const auto movie = a_list.GetMovie();
			if (!movie) {
				return false;
			}
			Scaleform::GFx::Value entry, about;
			movie->CreateObject(&entry);
			movie->CreateArray(&about);
			if (!entry.IsObject() || !about.IsArray() || !about.PushBack(Scaleform::GFx::Value(a_perk.about))) {
				return false;
			}
			entry.SetMember("clipName", Scaleform::GFx::Value(kNoPerk));
			entry.SetMember("SWFFile", Scaleform::GFx::Value(kPicture));
			entry.SetMember("rank", Scaleform::GFx::Value(std::uint32_t{ 1 }));
			entry.SetMember("maxRank", Scaleform::GFx::Value(std::uint32_t{ 1 }));
			entry.SetMember("text", Scaleform::GFx::Value(a_perk.name));
			entry.SetMember("available", Scaleform::GFx::Value(false));
			entry.SetMember("descriptions", about);
			return a_list.PushBack(entry);
		}

		void UpdateDataHook(RE::PipboyPerksMenu* a_menu)
		{
			g_original(a_menu);
			const std::uint32_t had = Distance::had;
			if (!had || !a_menu || !a_menu->dataObj || !a_menu->dataObj->IsObject()) {
				return;
			}
			Scaleform::GFx::Value list;
			if (!a_menu->dataObj->GetMember("PerksList", &list) || !list.IsArray()) {
				return;
			}
			const auto  games = list.GetArraySize();
			std::string added;
			for (std::size_t i = 0; i < Distance::kPerks; ++i) {
				if (had >> i & 1u) {
					added += std::format("{}{}{}", added.empty() ? "" : ", ", Distance::kKinds[i].name, Add(list, Distance::kKinds[i]) ? "" : " (the movie took it NOT)");
				}
			}
			static std::string last;  // the game's main thread; the log says it once
			if (added != last) {
				last = added;
				REX::INFO("ride perks: in the Pip-Boy's list after the game's {}: {}", games, added);
			}
		}
	}

	void Install()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::PipboyPerksMenu[0] };
		g_original = reinterpret_cast<UpdateDataFn>(vtbl.write_vfunc(2, reinterpret_cast<std::uintptr_t>(&UpdateDataHook)));
		REX::INFO("hooked PipboyPerksMenu vfunc 2 (UpdateData): the perks for the distance ridden, in the Pip-Boy (build 225)");
	}
}
