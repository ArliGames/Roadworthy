#pragma once

#include "BikeLook.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

// The junk that building and repairing the bike is paid with: hers, and since build 69 that of her settlement when the bike stands in
// one (Arli's idea, agreed 2026-12-14). As at the game's workbenches: the settlement's storage first, then that of the settlements
// supply lines connect it to, her own last. Main thread only. Fusion cores are not in here: those are only ever hers.
namespace Junk
{
	using Ref = RE::NiPointer<RE::TESObjectREFR>;

	// the storages the bike can be paid from where it stands, in the order they are used; none outside her settlements
	std::vector<Ref> Storages(RE::TESObjectREFR* a_bike);

	// how many of a component the junk in there is worth
	int CountOf(RE::TESObjectREFR* a_from, std::size_t a_which);

	// takes a price out of the storages and then out of hers; what it did, for the log
	std::string Pay(std::span<const Ref> a_storages, RE::PlayerCharacter* a_player, std::span<const BikeLook::Need> a_price);

	// Who pays how much of one component. Like the workbenches: loose scrap from everywhere first, then junk is broken up for the
	// rest. a_loose and a_all say how many place i has (loose scrap, with junk); a_take takes that many there. Returns what is missing.
	template <class Loose, class All, class Take>
	int Share(std::size_t a_places, int a_need, Loose a_loose, All a_all, Take a_take)
	{
		const auto round = [&](auto a_has) {
			for (std::size_t i = 0; i < a_places && a_need > 0; ++i) {
				if (const int n = std::min(a_need, a_has(i)); n > 0) {
					a_take(i, n);
					a_need -= n;
				}
			}
		};
		round(a_loose);
		round(a_all);
		return a_need;
	}
}
