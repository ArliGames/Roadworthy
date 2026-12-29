#pragma once

#include "BikeLook.h"
#include "BikeWear.h"
#include "Mods.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Build 222: what a save keeps of each part's Model (co-save record MODL), and what the records of builds up to 221 mean now. Numbers only
// (tools\simtest\models.cpp). The old records (LOOK, BULT, WEAR) are still written, so that 1.5.0 can read a save of this build too.
namespace PartsSave
{
	using namespace BikeLook;

	struct Part
	{
		std::uint8_t                   model{ 0 };
		std::uint8_t                   owned{ 1 };      // the models that are hers, a bit each
		std::uint8_t                   misc{ 0 };       // for the Misc slot; 0 = none
		std::uint8_t                   miscOwned{ 0 };  // and what is hers for it
		std::array<float, kModels> lost{};          // percent gone of each model

		bool operator==(const Part&) const = default;
	};
	using Parts = std::array<Part, kParts>;
	static_assert(sizeof(Part) == 20 && sizeof(Parts) == 120);

	using OldLost = std::array<std::array<float, 2>, kParts>;  // WEAR: [part][0 = old, 1 = built]

	inline float Clean(float a_gone) { return std::isfinite(a_gone) ? std::clamp(a_gone, 0.0f, 100.0f) : 0.0f; }

	inline Parts ToSave()
	{
		Parts      out{};
		const auto now = models.load();
		for (std::size_t i = 0; i < kParts; ++i) {
			if (HasModels(i)) {
				out[i].misc = Mods::On(i);  // build 226
				for (std::uint8_t mod = 1; mod < Mods::kMods; ++mod) {
					out[i].miscOwned |= Mods::kKinds[mod].part == i && Mods::Hers(mod) ? static_cast<std::uint8_t>(1u << mod) : std::uint8_t{ 0 };
				}
				out[i].model = now[i];
				out[i].owned = static_cast<std::uint8_t>(1u | ((owned >> (i * kModels)) & 0xFu));
				for (std::size_t m = 0; m < kModels; ++m) {
					out[i].lost[m] = BikeWear::lost[i][m];
				}
			}
		}
		return out;
	}

	// a model or a bit this build doesn't know: the best one it does know that is hers
	inline void Restore(const Parts& a_parts)
	{
		Models        now{};
		std::uint32_t hers = 0;
		Mods::fitted = Mods::Fitted{};  // build 226: a mod this build doesn't know, or on another part: none
		Mods::owned = 0;
		for (std::size_t i = 0; i < kParts; ++i) {
			if (!HasModels(i)) {
				continue;
			}
			const auto& p = a_parts[i];
			for (std::uint8_t mod = 1; mod < Mods::kMods; ++mod) {
				if (Mods::kKinds[mod].part == i && (p.miscOwned >> mod & 1u || p.misc == mod)) {
					Mods::owned |= 1u << mod;
				}
			}
			if (p.misc < Mods::kMods && Mods::kKinds[p.misc].part == i) {
				Mods::Fit(i, p.misc);
			}
			now[i] = p.model < kModels ? p.model : static_cast<std::uint8_t>(kModelD);
			hers |= ((p.owned & 0xFu) | 1u | (1u << now[i])) << (i * kModels);
			for (std::size_t m = 0; m < kModels; ++m) {
				BikeWear::lost[i][m] = Clean(p.lost[m]);
			}
		}
		models = now;
		shownModels = now;
		owned = hers;
	}

	// A save of builds up to 221. A part with a finish was a pre-war one: Model B with the same look. One that was built but isn't on the bike is hers, and so
	// are pre-war panels that were on once (they have a wear of their own), as going back to them was only the paint.
	inline void FromOld(const Look& a_look, std::uint32_t a_built, const OldLost& a_lost)
	{
		Parts parts{};
		for (std::size_t i = 0; i < kParts; ++i) {
			if (!HasModels(i)) {
				continue;
			}
			auto& p = parts[i];
			p.lost[kModelA] = a_lost[i][0];
			p.lost[kModelB] = a_lost[i][1];
			p.model = a_look[i].finish != 0 ? kModelB : kModelA;
			if (p.model == kModelB || (i != kPanels && a_built & (1u << i)) || Clean(a_lost[i][1]) > 0.0f) {
				p.owned |= 1u << kModelB;
			}
		}
		Restore(parts);
	}

	// the old records, for 1.5.0: a part that is a Model B or better counts as built, and its wear as the pre-war part's
	inline std::uint32_t OldBuilt()
	{
		std::uint32_t out = built & (1u << kTrim);
		for (std::size_t i = kTrim + 1; i < kParts; ++i) {
			if ((owned >> (i * kModels)) & 0xEu) {
				out |= 1u << i;
			}
		}
		return out;
	}
	inline OldLost OldWear()
	{
		OldLost    out{};
		const auto now = models.load();
		for (std::size_t i = 0; i < kParts; ++i) {
			if (HasModels(i)) {
				out[i] = { BikeWear::lost[i][kModelA], BikeWear::lost[i][now[i] == kModelA ? static_cast<std::uint8_t>(kModelB) : now[i]] };
			}
		}
		return out;
	}

	// The part as it was found has only its original look: said once more after a save is read, whatever it holds.
	inline void Agree()
	{
		const auto now = models.load();
		auto       look = fitted.load();
		for (std::size_t i = kTrim + 1; i < kParts; ++i) {
			if (now[i] == kModelA) {
				look[i] = {};
			}
		}
		fitted = look;
		shown = look;
	}

	// a new game, or before a save is read
	inline void Reset()
	{
		models = Models{};
		shownModels = Models{};
		owned = 0;
		Mods::fitted = Mods::Fitted{};
		Mods::owned = 0;
		for (auto& part : BikeWear::lost) {
			for (auto& model : part) {
				model = 0.0f;
			}
		}
	}
}
