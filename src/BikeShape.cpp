#include "BikeShape.h"
#include "Fenders.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace BikeShape
{
	namespace
	{
#include "BikeSurfaces.inc"
		static_assert(std::size(kCounts) == BikeLook::kParts);

		constexpr float kNone = std::numeric_limits<float>::max();
		using PerPart = std::array<float, BikeLook::kParts>;

		Vec   operator-(const Vec& a, const Vec& b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
		Vec   operator+(const Vec& a, const Vec& b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
		Vec   operator*(const Vec& a, float s) { return { a[0] * s, a[1] * s, a[2] * s }; }
		float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
		Vec   Cross(const Vec& a, const Vec& b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }

		Vec Corner(std::uint16_t a_i) { return { kCorners[a_i][0] / 64.0f, kCorners[a_i][1] / 64.0f, kCorners[a_i][2] / 64.0f }; }

		// for each part the least of what a_measure says about its triangles; build 224: those of a fender only while it is on, or only those of the ones that are off
		template <class Measure>
		PerPart Least(Measure a_measure, bool a_missing = false)
		{
			PerPart     out;
			std::size_t next = 0;
			const auto  on = Fenders::fitted.load();
			for (std::size_t part = 0; part < out.size(); ++part) {
				out[part] = kNone;
				const std::size_t begin = next;
				for (const std::size_t end = next + kCounts[part]; next < end; ++next) {
					bool missing = false;
					for (const auto& f : kFenderParts) {
						missing = missing || (f.part == part && next - begin >= f.first && next - begin < f.first + f.count && !Fenders::On(on, f.which));
					}
					if (missing != a_missing) {
						continue;
					}
					const auto& t = kTriangles[next];
					out[part] = std::min(out[part], a_measure(Corner(t[0]), Corner(t[1]), Corner(t[2])));
				}
			}
			return out;
		}

		// how far along a line a triangle is met, kNone if it isn't (Moeller and Trumbore)
		float Meets(const Vec& a_from, const Vec& a_way, const Vec& a, const Vec& b, const Vec& c)
		{
			const Vec   ab = b - a, ac = c - a, h = Cross(a_way, ac);
			const float k = Dot(ab, h);
			if (std::abs(k) < 1e-9f) {
				return kNone;
			}
			const Vec   s = a_from - a, q = Cross(s, ab);
			const float u = Dot(s, h) / k, v = Dot(a_way, q) / k;
			return u < 0.0f || v < 0.0f || u + v > 1.0f ? kNone : Dot(ac, q) / k;
		}

		// how far a place is from a triangle, squared (Ericson, Real-Time Collision Detection, 5.1.5)
		float Away(const Vec& p, const Vec& a, const Vec& b, const Vec& c)
		{
			const auto to = [&](const Vec& q) { const Vec d = p - q; return Dot(d, d); };
			const Vec   ab = b - a, ac = c - a, ap = p - a, bp = p - b, cp = p - c;
			const float d1 = Dot(ab, ap), d2 = Dot(ac, ap), d3 = Dot(ab, bp), d4 = Dot(ac, bp), d5 = Dot(ab, cp), d6 = Dot(ac, cp);
			if (d1 <= 0.0f && d2 <= 0.0f) {
				return to(a);
			}
			if (d3 >= 0.0f && d4 <= d3) {
				return to(b);
			}
			if (const float vc = d1 * d4 - d3 * d2; vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
				return to(a + ab * (d1 / (d1 - d3)));
			}
			if (d6 >= 0.0f && d5 <= d6) {
				return to(c);
			}
			if (const float vb = d5 * d2 - d1 * d6; vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
				return to(a + ac * (d2 / (d2 - d6)));
			}
			const float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
			if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) {
				return to(b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))));
			}
			const float all = va + vb + vc;
			return all > 0.0f ? to(a + ab * (vb / all) + ac * (vc / all)) : to(a);
		}

		PerPart Distances(const Vec& a_at)
		{
			return Least([&](const Vec& a, const Vec& b, const Vec& c) { return Away(a_at, a, b, c); });
		}

		// the parts that have a number, the smallest first
		Order Sorted(const PerPart& a_by)
		{
			Order out;
			for (std::size_t i = 0; i < a_by.size(); ++i) {
				if (a_by[i] != kNone) {
					out.part[out.count++] = static_cast<std::uint8_t>(i);
				}
			}
			std::ranges::sort(out.part.begin(), out.part.begin() + out.count, {}, [&](std::uint8_t a_part) { return a_by[a_part]; });
			return out;
		}
	}

	Order Along(const Vec& a_at, const Vec& a_way)
	{
		const Vec  way = a_way * (1.0f / std::sqrt(Dot(a_way, a_way)));
		const Vec  from = a_at - way * 300.0f;  // before all of the bike
		const auto line = [&](const Vec& a_from) {
			return Least([&](const Vec& a, const Vec& b, const Vec& c) { return Meets(a_from, way, a, b, c); });
		};
		auto out = Sorted(line(from));
		// Its solid shapes are simpler than the model and fill some gaps in it. A bullet stopped there counts for what is closest to its line.
		const Vec side = Cross(way, std::abs(way[2]) < 0.9f ? Vec{ 0.0f, 0.0f, 1.0f } : Vec{ 1.0f, 0.0f, 0.0f });
		const Vec right = side * (1.0f / std::sqrt(Dot(side, side))), up = Cross(right, way);
		for (float wide = 1.0f; !out.count && wide <= 32.0f; wide *= 2.0f) {
			PerPart first;
			first.fill(kNone);
			for (int i = 0; i < 8; ++i) {
				const float turn = static_cast<float>(i) * 0.785398f;
				const auto  met = line(from + right * (wide * std::cos(turn)) + up * (wide * std::sin(turn)));
				std::ranges::transform(first, met, first.begin(), [](float a, float b) { return std::min(a, b); });
			}
			out = Sorted(first);
		}
		return out.count ? out : Around(a_at);
	}

	float First(const Vec& a_from, const Vec& a_way)
	{
		const auto ahead = Least([&](const Vec& a, const Vec& b, const Vec& c) {
			const float far = Meets(a_from, a_way, a, b, c);
			return far >= 0.0f ? far : kNone;
		});
		return *std::ranges::min_element(ahead);
	}

	Order Around(const Vec& a_at) { return Sorted(Distances(a_at)); }

	bool OnMissingFender(const Vec& a_at)
	{
		const auto away = [&](const Vec& a, const Vec& b, const Vec& c) { return Away(a_at, a, b, c); };
		const auto gone = Least(away, true), there = Least(away);
		return *std::ranges::min_element(gone) < *std::ranges::min_element(there);
	}

	std::uint32_t Under(const Vec& a_at)
	{
		// a hole is about 13 units across: it is on every part this close to its middle, and on the nearest one in any case
		constexpr float kReach = 5.0f;

		const auto    near = Distances(a_at);
		std::uint32_t out = 1u << (std::ranges::min_element(near) - near.begin());
		for (std::size_t i = 0; i < near.size(); ++i) {
			out |= near[i] <= kReach * kReach ? 1u << i : 0u;
		}
		return out;
	}
}
