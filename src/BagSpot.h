#pragma once

#include "BikeShape.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Build 184: where on the bike the saddlebags hang, and whether she looks at one of them (numbers only, tested by
// tools\simtest\bagspot.cpp). Places and directions are the bike's own, as in BikeShape.h: x to its left, y- = front, z up.
namespace BagSpot
{
	using BikeShape::Vec;

	// The satchel as drawn for Arli (assets\design\saddlebags_2.png, D) reaches from the fender (x 11) to x 26.7, y 56 to 86,
	// z 32 to 62.5; about 4 units (6 cm) more all round. The other one is its mirror image.
	inline constexpr Vec kLow{ 10.0f, 52.0f, 28.0f }, kHigh{ 30.0f, 90.0f, 66.0f };

	// How far along a line it comes into one of the two, in lengths of a_way; 0 = it starts inside one, negative = it misses both.
	inline float Enters(const Vec& a_from, const Vec& a_way)
	{
		float best = -1.0f;
		for (const float side : { 1.0f, -1.0f }) {
			float in = 0.0f, out = 1e30f;  // only what is ahead
			for (std::size_t k = 0; k < 3 && in <= out; ++k) {
				const float s = k == 0 ? side : 1.0f, from = a_from[k] * s, way = a_way[k] * s;
				if (std::abs(way) < 1e-6f) {
					if (from < kLow[k] || from > kHigh[k]) {
						out = -1.0f;
					}
					continue;
				}
				float a = (kLow[k] - from) / way, b = (kHigh[k] - from) / way;
				if (a > b) {
					std::swap(a, b);
				}
				in = std::max(in, a);
				out = std::min(out, b);
			}
			if (in <= out && (best < 0.0f || in < best)) {
				best = in;
			}
		}
		return best;
	}

	// She looks at a saddlebag: the middle of her view meets one before it meets anything of the bike itself. a_way is one unit long.
	inline bool LookedAt(const Vec& a_from, const Vec& a_way)
	{
		const float bag = Enters(a_from, a_way);
		return bag >= 0.0f && bag <= BikeShape::First(a_from, a_way) + 1.0f;
	}
}
