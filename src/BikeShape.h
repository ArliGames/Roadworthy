#pragma once

#include "BikeLook.h"

#include <array>
#include <cstddef>
#include <cstdint>

// Build 66: which part of the bike is where. For the bullet holes (build 65) and for shots (Gunfire.h).
// Places and directions are the bike's own: game units from its middle on the ground, x to the side, y- = front, z up.
namespace BikeShape
{
	using Vec = std::array<float, 3>;

	// some of the bike's parts in order, the first one first
	struct Order
	{
		std::array<std::uint8_t, BikeLook::kParts> part{};
		std::size_t                                count{ 0 };

		const std::uint8_t* begin() const { return part.data(); }
		const std::uint8_t* end() const { return part.data() + count; }
	};

	// What a bullet meets on its way, at a place it goes through and the way it flies (any length but 0). If it only goes through
	// gaps: the part it comes closest to.
	Order Along(const Vec& a_at, const Vec& a_way);

	// Build 184: how far along a line the first of the bike's surfaces is, in lengths of a_way; a very large number: it meets none.
	float First(const Vec& a_from, const Vec& a_way);

	// all parts, the nearest first
	Order Around(const Vec& a_at);

	// the parts a bullet hole at this place is on, a bit each
	std::uint32_t Under(const Vec& a_at);

	// Build 224: this place is on a fender that is off, so what is there hangs in the air. (All of the above is without the fenders that are off.)
	bool OnMissingFender(const Vec& a_at);
}
