#pragma once

// The game turns a reference's three angles into a rotation matrix with some
// Euler convention we can't read from headers. We learn it at runtime
// (Calibrate in Driver.cpp) by setting known angles and reading back the
// node's matrix, then invert it numerically each frame.
//
// Convention id: order (0..5: XYZ XZY YXZ YZX ZXY ZYX) + 6 * negateAngles + 12 * transpose.

#include "VMath.h"

#include <array>
#include <cmath>

namespace EulerFit
{
	using VMath::Mat3;
	using VMath::Vec3;

	constexpr int kConventions = 24;

	inline const char* OrderName(int a_conv)
	{
		static constexpr const char* names[6] = { "XYZ", "XZY", "YXZ", "YZX", "ZXY", "ZYX" };
		return names[a_conv % 6];
	}

	inline Mat3 Rx(float a)
	{
		Mat3 r;
		const float c = std::cos(a), s = std::sin(a);
		r.m[1][1] = c; r.m[1][2] = -s;
		r.m[2][1] = s; r.m[2][2] = c;
		return r;
	}
	inline Mat3 Ry(float a)
	{
		Mat3 r;
		const float c = std::cos(a), s = std::sin(a);
		r.m[0][0] = c; r.m[0][2] = s;
		r.m[2][0] = -s; r.m[2][2] = c;
		return r;
	}
	inline Mat3 Rz(float a)
	{
		Mat3 r;
		const float c = std::cos(a), s = std::sin(a);
		r.m[0][0] = c; r.m[0][1] = -s;
		r.m[1][0] = s; r.m[1][1] = c;
		return r;
	}

	inline Mat3 Build(int a_conv, const Vec3& a_angles)
	{
		const float sgn = ((a_conv / 6) % 2) ? -1.0f : 1.0f;
		const Mat3  X = Rx(a_angles.x * sgn), Y = Ry(a_angles.y * sgn), Z = Rz(a_angles.z * sgn);
		Mat3        m;
		switch (a_conv % 6) {
		case 0: m = X * Y * Z; break;
		case 1: m = X * Z * Y; break;
		case 2: m = Y * X * Z; break;
		case 3: m = Y * Z * X; break;
		case 4: m = Z * X * Y; break;
		default: m = Z * Y * X; break;
		}
		return (a_conv / 12) ? m.Transposed() : m;
	}

	inline float Error(const Mat3& a, const Mat3& b)
	{
		float e = 0.0f;
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j)
				e = std::max(e, std::fabs(a.m[i][j] - b.m[i][j]));
		return e;
	}

	// best convention for an observed matrix produced from known angles
	inline int Find(const Mat3& a_observed, const Vec3& a_angles, float& a_err)
	{
		int best = -1;
		a_err = 1e9f;
		for (int c = 0; c < kConventions; ++c) {
			const float e = Error(Build(c, a_angles), a_observed);
			if (e < a_err) {
				a_err = e;
				best = c;
			}
		}
		return best;
	}

	namespace detail
	{
		inline float Residual(int a_conv, const Mat3& a_target, const Vec3& a, std::array<float, 9>& r)
		{
			const Mat3 m = Build(a_conv, a);
			float      sum = 0.0f;
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j) {
					r[i * 3 + j] = m.m[i][j] - a_target.m[i][j];
					sum += r[i * 3 + j] * r[i * 3 + j];
				}
			return sum;
		}

		inline Vec3 GaussNewton(int a_conv, const Mat3& a_target, Vec3 a, float& a_cost)
		{
			std::array<float, 9> r{}, rp{};
			for (int it = 0; it < 8; ++it) {
				a_cost = Residual(a_conv, a_target, a, r);
				if (a_cost < 1e-10f) {
					break;
				}
				float     J[9][3];
				const float eps = 1e-3f;
				for (int k = 0; k < 3; ++k) {
					Vec3 ap = a;
					(k == 0 ? ap.x : k == 1 ? ap.y : ap.z) += eps;
					Residual(a_conv, a_target, ap, rp);
					for (int i = 0; i < 9; ++i)
						J[i][k] = (rp[i] - r[i]) / eps;
				}
				// (J^T J + lambda I) d = J^T r
				float A[3][3]{}, g[3]{};
				for (int i = 0; i < 9; ++i)
					for (int p = 0; p < 3; ++p) {
						g[p] += J[i][p] * r[i];
						for (int q = 0; q < 3; ++q)
							A[p][q] += J[i][p] * J[i][q];
					}
				for (int p = 0; p < 3; ++p)
					A[p][p] += 1e-6f;
				const float det = A[0][0] * (A[1][1] * A[2][2] - A[1][2] * A[2][1]) -
				                  A[0][1] * (A[1][0] * A[2][2] - A[1][2] * A[2][0]) +
				                  A[0][2] * (A[1][0] * A[2][1] - A[1][1] * A[2][0]);
				if (std::fabs(det) < 1e-12f) {
					break;
				}
				auto solve = [&](int col) {
					float M[3][3];
					for (int p = 0; p < 3; ++p)
						for (int q = 0; q < 3; ++q)
							M[p][q] = (q == col) ? g[p] : A[p][q];
					return (M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) -
							   M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) +
							   M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0])) /
					       det;
				};
				a.x -= solve(0);
				a.y -= solve(1);
				a.z -= solve(2);
			}
			a_cost = Residual(a_conv, a_target, a, r);
			return a;
		}
	}

	// angles that reproduce a_target under a_conv; warm-started from a_guess
	inline Vec3 Solve(int a_conv, const Mat3& a_target, const Vec3& a_guess)
	{
		float      bestCost = 1e9f;
		Vec3       best = a_guess;
		const Vec3 fwd = a_target.Col(1);
		const float yaw = std::atan2(fwd.x, fwd.y);
		const Vec3 starts[] = { a_guess, { 0, 0, 0 }, { 0, 0, yaw }, { 0, 0, -yaw } };
		for (const auto& s : starts) {
			float      cost = 0.0f;
			const Vec3 a = detail::GaussNewton(a_conv, a_target, s, cost);
			if (cost < bestCost) {
				bestCost = cost;
				best = a;
			}
			if (bestCost < 1e-8f) {
				break;
			}
		}
		// wrap to [-pi, pi]
		auto wrap = [](float v) { return std::remainder(v, 6.28318530718f); };
		return { wrap(best.x), wrap(best.y), wrap(best.z) };
	}
}
