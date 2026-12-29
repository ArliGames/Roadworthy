#pragma once

#include "BikeLook.h"
#include "Vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

// Build 55: how worn each part is. Crashes, hard landings and riding wear the parts down (Driver.cpp), the Modify screen shows
// and repairs it. Build 59: worn parts work worse, and a broken one stops the engine. Agreed with Arli, 2026-12-13 and 14.
namespace BikeWear
{
	using BikeLook::Need;

	// the trim is only looks
	constexpr bool Wears(std::size_t a_part) { return a_part < BikeLook::kParts && a_part != BikeLook::kTrim; }

	// What is gone of a part, in percent: 0 = whole, 100 = broken. Each model of a part (build 222; up to 221 the old one and the pre-war one) keeps
	// its own, so putting another one on doesn't repair anything. New paint doesn't either.
	inline std::array<std::array<std::atomic<float>, BikeLook::kModels>, BikeLook::kParts> lost{};

	inline std::atomic<float>& Of(std::size_t a_part) { return lost[a_part][BikeLook::models.load()[a_part]]; }

	// Build 65: parts that have just been repaired or swapped for another model, a bit each: Driver.cpp takes their bullet holes off
	// the bike. New paint is neither.
	inline std::atomic<std::uint32_t> renewed{ 0 };
	inline void                       Renew(std::size_t a_part) { renewed |= 1u << a_part; }

	// The condition as the list says it, in whole percents. Under half a percent isn't worth a repair; 0 is only for a broken part.
	inline int ShownOf(float gone)
	{
		return gone < 0.5f ? 100 : gone >= 100.0f ? 0 : std::clamp(static_cast<int>(std::lround(100.0f - gone)), 1, 99);
	}
	inline int Shown(std::size_t a_part) { return ShownOf(Of(a_part)); }

	// ------------------------------------------------------------------ what does it
	using Moto::Impact;

	// How much of a blow each part takes, in BikeLook's order: panels, trim, engine, frame, fork, wheels. The wheels take half as much
	// since build 56: in Arli's first test they had lost 16.4 % to three knocks and two landings, and 0.3 % to riding.
	inline constexpr float kShare[Impact::kKinds][BikeLook::kParts]{
		{ 1.0f, 0.0f, 0.25f, 0.4f, 1.0f, 0.25f },   // head-on
		{ 1.0f, 0.0f, 0.5f, 0.4f, 0.25f, 0.125f },  // from the side
		{ 1.0f, 0.0f, 0.0f, 0.4f, 0.0f, 0.25f },    // backwards
		{ 0.0f, 0.0f, 0.2f, 0.5f, 1.0f, 0.5f },     // coming down
	};

	// Percent a blow takes off the part that gets the most of it. Like its energy it goes with the square of the speed it took away;
	// little knocks do nothing. Into a wall at 20 km/h: 4, at 40: 18, at 55 (flat out on a road): 35. Off an edge 2 m high: nothing,
	// 3 m: 4, 5 m: 12 (tools\simtest\blows.cpp).
	inline float Harm(const Impact& a_blow)
	{
		const float kmh = a_blow.speed * 3.6f;
		return a_blow.kind == Impact::kLanding ? 0.0150f * std::max(kmh * kmh - 20.0f * 20.0f, 0.0f) : 0.0120f * std::max(kmh * kmh - 10.0f * 10.0f, 0.0f);
	}

	// Build 57: what coming down hard sounds like, from where it starts to do harm. Picked by Arli: the game's sounds for a car hitting
	// the ground, the light one and from 10 % (about 4.5 m) on the heavy one. Forms in Fallout4.esm; 0 = nothing to be heard.
	inline std::uint32_t LandingSound(const Impact& a_blow)
	{
		const float harm = a_blow.kind == Impact::kLanding ? Harm(a_blow) : 0.0f;
		return harm <= 0.0f ? 0 : harm < 10.0f ? 0x0005BAD9 : 0x0005BAD7;  // PHYMetalAutoMediumL, PHYMetalAutoMediumH
	}

	// Build 58: a crash into something solid, picked by Arli: the game's big piece of metal dropped, each time at another pitch. From the
	// least on that the list shows, half a percent (about 12 km/h): leaning on a wall and scraping along it stay silent.
	inline constexpr std::uint8_t kCrashPitch = 20;  // percent up or down, at random (the record itself: 3)
	inline std::uint32_t CrashSound(float a_speed)
	{
		return Harm({ Impact::kFront, a_speed }) < 0.5f ? 0 : 0x0005CEF9;  // PHYGenericMetalLargeH
	}

	// Build 71: a part breaks and pieces fly off it: the sound of a piece of power armor coming off (FXExplosionPowerArmorPart), picked
	// with Arli for this in build 57
	inline constexpr std::uint32_t kBreakSound = 0x00077D4F;

	// ------------------------------------------------------------------ what it does (build 59)
	// Down to half of its condition a part works like new. From there it gets worse evenly, up to 1 just before it breaks.
	inline float Worn(std::size_t a_part) { return std::clamp((Of(a_part) - 50.0f) / 50.0f, 0.0f, 1.0f); }

	inline bool Broken(std::size_t a_part) { return Of(a_part) >= 100.0f; }

	// Build 70: whether a part looks wrecked while the bike has these models on. Each keeps its own wear, so in the Modify screen a whole one
	// looks whole even while the broken one is fitted; paint doesn't mend anything. The trim goes with the panels it sits on.
	inline bool Wrecked(std::size_t a_part, const BikeLook::Models& a_models)
	{
		const auto part = a_part == BikeLook::kTrim ? static_cast<std::size_t>(BikeLook::kPanels) : a_part;
		return lost[part][a_models[part]] >= 100.0f;
	}

	// Build 70: whether a part is so worn that it may break soon: from here on it also works worse (Worn)
	inline bool MayBreak()
	{
		for (std::size_t i = 0; i < BikeLook::kParts; ++i) {
			if (Wears(i) && Of(i) >= 50.0f) {
				return true;
			}
		}
		return false;
	}

	// Numbers from tools\simtest\worn.cpp. At the worst: engine 0 to 30 km/h in 3.9 s instead of 1.7, top 47 km/h instead of 56, hills up
	// to 18 degrees instead of 40; fork 9.4 m for the tightest circle instead of 5.5; wheels 12 m to stop from 45 km/h instead of 7.5, top 45.
	// Only a broken engine stops the bike (Arli, builds 62 and 63). With the others broken it gets her home, badly: fork 14 m for the
	// tightest circle; wheels top 34, 7 m to stop from 30 km/h instead of 3.4. A broken frame doesn't slow it down (Arli, build 64), see PassedOn.
	inline Moto::PartsWork Work()
	{
		const bool wheels = Broken(BikeLook::kWheels);
		return {
			.drive = 1.0f - 0.5f * Worn(BikeLook::kEngine),
			.steer = Broken(BikeLook::kFork) ? 0.38f : 1.0f - 0.4f * Worn(BikeLook::kFork),
			.grip = wheels ? 0.45f : 1.0f - 0.4f * Worn(BikeLook::kWheels),
			.topSpeed = wheels ? 0.55f : 1.0f - 0.25f * Worn(BikeLook::kWheels),
		};
	}

	// a worn frame passes more of every blow on to the other parts, up to half as much again; a broken one twice as much
	inline float PassedOn(std::size_t a_part) { return a_part == BikeLook::kFrame ? 1.0f : Broken(BikeLook::kFrame) ? 2.0f : 1.0f + 0.5f * Worn(BikeLook::kFrame); }

	// ------------------------------------------------------------------ pre-war parts (build 75, agreed with Arli, 2026-12-13)
	// A pre-war part takes half of every blow, landing, shot and explosion. Riding wears pre-war wheels half as fast already
	// (WheelsPreWarKm, build 55), so that isn't halved again. The pre-war engine makes a fusion core last half as long again.
	// Build 222 (agreed with Arli, 2026-12-28): by the part's Model, whatever it looks like. B is the pre-war part; C and D take less still, but use no
	// less of a core and roll no longer than B, so that nothing adds up further with her perk Nuclear Physicist.
	inline constexpr float kTakes[BikeLook::kModels]{ 1.0f, 0.5f, 0.4f, 0.3f };
	inline constexpr float kPreWarCoreUse = 1.0f / 1.5f;
	inline bool            PreWar(std::size_t a_part) { return BikeLook::models.load()[a_part] != BikeLook::kModelA; }  // Model B or better
	inline float           Toughness(std::size_t a_part) { return kTakes[BikeLook::models.load()[a_part]]; }
	inline float           CoreUse() { return PreWar(BikeLook::kEngine) ? kPreWarCoreUse : 1.0f; }

	// ------------------------------------------------------------------ shots and explosions (build 66, agreed with Arli, 2026-12-14)
	// A whole part breaks after this much damage of the game's kind: 28 hits from a 10mm pistol (18), 14 from a hunting rifle (37).
	inline constexpr float kToBreak = 500.0f;

	// How much of a hit the panels keep from what is behind them: all of it down to half of their condition, from there less and
	// less, broken ones nothing. They themselves take all of it either way.
	inline float Shield() { return 1.0f - Worn(BikeLook::kPanels); }

	// The trim sits on the panels and doesn't wear by itself.
	constexpr bool OnPanels(std::size_t a_part) { return a_part == BikeLook::kPanels || a_part == BikeLook::kTrim; }

	using Takes = std::array<float, BikeLook::kParts>;  // percent for each part

	// a bullet: the first part it meets takes it (BikeShape.h has the order); what gets through the panels goes on to the next
	template <class Parts>
	Takes Shot(float a_damage, const Parts& a_way)
	{
		Takes out{};
		float rest = std::max(a_damage, 0.0f) / kToBreak * 100.0f;
		bool  panels = false;
		for (const std::size_t part : a_way) {
			if (!OnPanels(part)) {
				out[part] = rest * PassedOn(part) * Toughness(part);
				break;
			}
			if (!panels) {
				panels = true;
				out[BikeLook::kPanels] = rest * PassedOn(BikeLook::kPanels) * Toughness(BikeLook::kPanels);
				rest *= 1.0f - Shield();  // what they let through doesn't depend on what they are made of
			}
		}
		return out;
	}

	// an explosion: every part takes it, but only half of it as long as the panels hold
	inline Takes Blast(float a_damage, float a_share = 1.0f)  // a_share: Mods::BlastShare, build 227
	{
		Takes       out{};
		const float all = std::max(a_damage, 0.0f) / kToBreak * 100.0f * a_share;
		for (std::size_t i = 0; i < out.size(); ++i) {
			if (Wears(i)) {
				out[i] = all * (i == BikeLook::kPanels ? 1.0f : 1.0f - 0.5f * Shield()) * PassedOn(i) * Toughness(i);
			}
		}
		return out;
	}

	// Which parts are broken, a bit each. The panels too (build 68): they only look bad, but no longer protect anything.
	inline std::uint32_t BrokenParts()
	{
		std::uint32_t out = 0;
		for (const auto part : { BikeLook::kPanels, BikeLook::kEngine, BikeLook::kFrame, BikeLook::kFork, BikeLook::kWheels }) {
			out |= Broken(part) ? 1u << part : 0u;
		}
		return out;
	}
	inline std::string Names(std::uint32_t a_parts)  // "frame, fork and wheels"
	{
		constexpr std::pair<std::size_t, const char*> names[]{ { BikeLook::kPanels, "body panels" }, { BikeLook::kEngine, "engine" }, { BikeLook::kFrame, "frame" }, { BikeLook::kFork, "fork" }, { BikeLook::kWheels, "wheels" } };
		std::vector<const char*> list;
		for (const auto& [part, name] : names) {
			if (a_parts & (1u << part)) {
				list.push_back(name);
			}
		}
		std::string out;
		for (std::size_t i = 0; i < list.size(); ++i) {
			out += std::format("{}{}", i == 0 ? "" : i + 1 == list.size() ? " and " : ", ", list[i]);
		}
		return out;
	}
	inline bool Runs() { return !Broken(BikeLook::kEngine); }

	inline void Take(std::size_t a_part, float a_percent)
	{
		auto& gone = Of(a_part);
		gone = std::clamp(gone + a_percent, 0.0f, 100.0f);
	}

	inline constexpr const char* kNames[BikeLook::kParts]{ "panels", "trim", "engine", "frame", "fork", "wheels" };  // for the log

	// for the log: what is on the bike, with a decimal more than the list shows
	inline std::string Conditions()
	{
		std::string out;
		for (std::size_t i = 0; i < BikeLook::kParts; ++i) {
			if (Wears(i)) {
				out += std::format("{}{} {:.1f}", out.empty() ? "" : ", ", kNames[i], 100.0f - Of(i));
			}
		}
		return out;
	}

	// ------------------------------------------------------------------ repairing
	// What making a broken part whole again takes: half of what building one costs. The panels' prices are for paint only, so theirs
	// is for the sheet metal. Every model is the same.
	inline constexpr Need kPanelsRepair[]{ { BikeLook::kSteel, 8 }, { BikeLook::kScrews, 3 }, { BikeLook::kAdhesive, 2 } };
	inline constexpr Need kEngineRepair[]{ { BikeLook::kSteel, 8 }, { BikeLook::kAluminum, 4 }, { BikeLook::kGears, 3 }, { BikeLook::kScrews, 3 }, { BikeLook::kOil, 2 } };
	inline constexpr Need kFrameRepair[]{ { BikeLook::kSteel, 10 }, { BikeLook::kScrews, 3 }, { BikeLook::kAdhesive, 1 } };
	inline constexpr Need kForkRepair[]{ { BikeLook::kSteel, 5 }, { BikeLook::kSprings, 2 }, { BikeLook::kRubber, 1 }, { BikeLook::kScrews, 1 } };
	inline constexpr Need kWheelsRepair[]{ { BikeLook::kRubber, 5 }, { BikeLook::kSteel, 4 }, { BikeLook::kScrews, 2 } };

	// what repairing a part completely costs now: the same share of the above as is gone of it, at least one of the first thing.
	// Nothing = there's nothing to repair.
	inline std::vector<Need> PriceOf(std::size_t a_part)
	{
		std::vector<Need> out;
		if (!Wears(a_part) || Shown(a_part) == 100) {
			return out;
		}
		const std::span<const Need> whole[]{ kPanelsRepair, {}, kEngineRepair, kFrameRepair, kForkRepair, kWheelsRepair };
		static_assert(std::size(whole) == BikeLook::kParts);
		const float share = Of(a_part) / 100.0f;
		for (const auto& n : whole[a_part]) {
			const int count = std::max(static_cast<int>(std::lround(n.count * share)), out.empty() ? 1 : 0);
			if (count > 0) {
				out.push_back({ n.what, count });
			}
		}
		return out;
	}
}
