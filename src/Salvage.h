#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

// Build 249 (a player's wish; Arli, 2027-01-01: "I like the idea of making it work like the other junk parts", "maybe just one or two from a bike wreck", with models
// the game has): the motorcycles that lie about in the world can be salvaged for parts. The parts are junk items of our own, so repairs take them like any other junk.
// One gear and one cylinder are a whole engine repair, two of a kind one of the others (BikeWear.h has what a repair takes; tested together by tools\simtest\salvage.cpp).
namespace Salvage
{
	struct Kind
	{
		const char*   name;
		std::uint32_t item;  // in Roadworthy.esp, where what it is made of is written (tools\esp\make_esp.py)
		int           odds;  // how often, against the others
	};
	enum Part : std::size_t { kGear, kCylinder, kTire, kForkClamp, kPanel, kParts };
	// the engine's two twice as often: a broken engine is the only thing that leaves her stranded
	inline constexpr Kind kKinds[kParts]{ { "Motorcycle Gear", 0x84A, 2 }, { "Motorcycle Cylinder", 0x84B, 2 }, { "Motorcycle Tire", 0x84C, 1 }, { "Motorcycle Fork Clamp", 0x84D, 1 },
		{ "Motorcycle Panel", 0x84E, 1 } };

	// What a wreck gives: one part or two, never two of the same. The three numbers are random ones from 0 to 1.
	struct Found
	{
		std::array<Part, 2> part{};
		std::size_t         count{ 0 };
	};
	constexpr Found Draw(float a_howMany, float a_first, float a_second)
	{
		Found out;
		const std::size_t many = a_howMany < 0.5f ? 1 : 2;
		for (const float at : { a_first, a_second }) {
			if (out.count == many) {
				break;
			}
			const auto taken = [&](std::size_t a_part) { return out.count && out.part[0] == a_part; };
			int        all = 0;
			for (std::size_t i = 0; i < kParts; ++i) {
				all += taken(i) ? 0 : kKinds[i].odds;
			}
			float       left = at * static_cast<float>(all);
			std::size_t pick = kParts;
			for (std::size_t i = 0; i < kParts; ++i) {
				if (taken(i)) {
					continue;
				}
				pick = i;  // the last one there is, should the number be a whole 1
				left -= static_cast<float>(kKinds[i].odds);
				if (left < 0.0f) {
					break;
				}
			}
			out.part[out.count++] = static_cast<Part>(pick);
		}
		return out;
	}

	// The wrecks she has been at: empty for as long as the game leaves a place alone that she has cleared (iHoursToRespawnCellCleared: 480 hours), then forgotten,
	// so the list stays short. Nothing is written on the wrecks themselves. Asked by the HUD and written by the button's press, which may be different threads.
	inline constexpr float kDaysEmpty = 20.0f;
	struct Entry
	{
		std::uint32_t wreck;  // its reference's form ID
		float         day;    // the game's days passed then
	};
	static_assert(sizeof(Entry) == 8);  // in saves (co-save record SALV: so many of these)
	inline constexpr std::size_t kMost = 1024;  // more than there are motorcycles: a list longer than that isn't ours

	class Emptied
	{
	public:
		bool Is(std::uint32_t a_wreck, float a_day) const
		{
			const std::scoped_lock l{ lock };
			return std::ranges::any_of(list, [&](const Entry& e) { return e.wreck == a_wreck && !Over(e, a_day); });
		}
		// how many are empty after this one
		std::size_t Add(std::uint32_t a_wreck, float a_day)
		{
			const std::scoped_lock l{ lock };
			std::erase_if(list, [&](const Entry& e) { return e.wreck == a_wreck || Over(e, a_day); });
			if (list.size() < kMost) {
				list.push_back({ a_wreck, a_day });
			}
			return list.size();
		}
		std::vector<Entry> ToSave(float a_day) const
		{
			const std::scoped_lock l{ lock };
			auto                   out = list;
			std::erase_if(out, [&](const Entry& e) { return Over(e, a_day); });
			return out;
		}
		void Restore(std::span<const Entry> a_saved)
		{
			const std::scoped_lock l{ lock };
			list.clear();
			for (const auto& e : a_saved) {
				if (e.wreck && std::isfinite(e.day) && list.size() < kMost) {
					list.push_back(e);
				}
			}
		}

	private:
		// the days only go back when another mod sets them: then nothing stays empty for longer than it would have
		static bool Over(const Entry& a_entry, float a_day) { return a_day - a_entry.day >= kDaysEmpty || a_entry.day - a_day > kDaysEmpty; }

		mutable std::mutex lock;
		std::vector<Entry> list;
	};
	inline Emptied emptied;

	// Whether a spot is on a wreck: its model's own bounds (Motorcycle_Dirty.nif, the record's OBND), a little wider, turned and placed as it lies there. About half the
	// world's motorcycles are scenery that the game has merged with what is around them: the crosshair's ray hits them but is told of no one thing, only where it hit.
	struct Spot
	{
		float x, y, z;
	};
	inline constexpr Spot  kLow{ -37.0f, -98.0f, 0.0f }, kHigh{ 37.0f, 98.0f, 98.0f };
	inline constexpr float kWider = 4.0f;
	inline constexpr float kFar = 150.0f;  // no part of it is farther from where it stands
	inline constexpr float kReach = 180.0f, kEyes = 120.0f;  // how far from her eyes the game lets her activate things (2F2B100), and how high they are

	constexpr bool InReach(const Spot& a_hit, const Spot& a_her)
	{
		const float x = a_hit.x - a_her.x, y = a_hit.y - a_her.y, z = a_hit.z - a_her.z - kEyes;
		return x * x + y * y + z * z <= kReach * kReach;
	}
	// the angles as in the game's records: about x, then y, then z, each clockwise
	inline bool On(const Spot& a_hit, const Spot& a_wreck, const Spot& a_angle, float a_scale)
	{
		const float cx = std::cos(a_angle.x), sx = std::sin(a_angle.x), cy = std::cos(a_angle.y), sy = std::sin(a_angle.y), cz = std::cos(a_angle.z), sz = std::sin(a_angle.z);
		const Spot  d{ a_hit.x - a_wreck.x, a_hit.y - a_wreck.y, a_hit.z - a_wreck.z };
		const Spot  a{ cz * d.x - sz * d.y, sz * d.x + cz * d.y, d.z };  // the turn about z undone
		const Spot  b{ cy * a.x + sy * a.z, a.y, -sy * a.x + cy * a.z };  // about y
		const Spot  c{ b.x, cx * b.y - sx * b.z, sx * b.y + cx * b.z };  // about x
		const auto  within = [&](float a_at, float a_low, float a_high) { return a_at >= a_low * a_scale - kWider && a_at <= a_high * a_scale + kWider; };
		return within(c.x, kLow.x, kHigh.x) && within(c.y, kLow.y, kHigh.y) && within(c.z, kLow.z, kHigh.z);
	}

	void Register();             // at data loaded: the items and the wrecks' records
	void Install(float (*)());   // the places in the game where wrecks are answered for; given: the game's days passed
}
