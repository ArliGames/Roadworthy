#pragma once

// Small float math for the vehicle sim (metres, Z up, body +Y forward, +X right).

#include <cmath>

namespace VMath
{
	struct Vec3
	{
		float x{ 0 }, y{ 0 }, z{ 0 };

		constexpr Vec3() = default;
		constexpr Vec3(float a_x, float a_y, float a_z) :
			x(a_x), y(a_y), z(a_z) {}

		Vec3  operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		Vec3  operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		Vec3  operator-() const { return { -x, -y, -z }; }
		Vec3  operator*(float s) const { return { x * s, y * s, z * s }; }
		Vec3  operator/(float s) const { return { x / s, y / s, z / s }; }
		Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
		Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
		Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }

		float Length() const { return std::sqrt(x * x + y * y + z * z); }
		Vec3  Normalized() const
		{
			const float l = Length();
			return l > 1e-8f ? *this / l : Vec3{ 0, 0, 0 };
		}
		bool IsFinite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
	};

	inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline Vec3  Cross(const Vec3& a, const Vec3& b)
	{
		return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	}
	inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

	// row-major 3x3, m[r][c]; columns are the body axes in world space
	struct Mat3
	{
		float m[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

		Vec3 operator*(const Vec3& v) const
		{
			return { m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
				m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
				m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z };
		}
		Mat3 operator*(const Mat3& o) const
		{
			Mat3 r;
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j)
					r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
			return r;
		}
		Mat3 Transposed() const
		{
			Mat3 r;
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j)
					r.m[i][j] = m[j][i];
			return r;
		}
		Vec3 Col(int c) const { return { m[0][c], m[1][c], m[2][c] }; }
		static Mat3 Diag(float a, float b, float c)
		{
			Mat3 r;
			r.m[0][0] = a; r.m[1][1] = b; r.m[2][2] = c;
			return r;
		}
	};

	struct Quat
	{
		float w{ 1 }, x{ 0 }, y{ 0 }, z{ 0 };

		static Quat AxisAngle(const Vec3& axis, float angle)
		{
			const Vec3  a = axis.Normalized();
			const float s = std::sin(angle * 0.5f);
			return { std::cos(angle * 0.5f), a.x * s, a.y * s, a.z * s };
		}

		Quat operator*(const Quat& o) const
		{
			return { w * o.w - x * o.x - y * o.y - z * o.z,
				w * o.x + x * o.w + y * o.z - z * o.y,
				w * o.y - x * o.z + y * o.w + z * o.x,
				w * o.z + x * o.y - y * o.x + z * o.w };
		}

		Quat Normalized() const
		{
			const float l = std::sqrt(w * w + x * x + y * y + z * z);
			return l > 1e-8f ? Quat{ w / l, x / l, y / l, z / l } : Quat{};
		}

		bool IsFinite() const { return std::isfinite(w) && std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }

		Mat3 ToMat3() const
		{
			Mat3 r;
			r.m[0][0] = 1 - 2 * (y * y + z * z);
			r.m[0][1] = 2 * (x * y - z * w);
			r.m[0][2] = 2 * (x * z + y * w);
			r.m[1][0] = 2 * (x * y + z * w);
			r.m[1][1] = 1 - 2 * (x * x + z * z);
			r.m[1][2] = 2 * (y * z - x * w);
			r.m[2][0] = 2 * (x * z - y * w);
			r.m[2][1] = 2 * (y * z + x * w);
			r.m[2][2] = 1 - 2 * (x * x + y * y);
			return r;
		}

		// q' = q + 0.5 * (0, w) * q * dt
		Quat Integrated(const Vec3& omega, float dt) const
		{
			const Quat o{ 0, omega.x, omega.y, omega.z };
			const Quat d = o * *this;
			return Quat{ w + 0.5f * dt * d.w, x + 0.5f * dt * d.x, y + 0.5f * dt * d.y, z + 0.5f * dt * d.z }.Normalized();
		}
	};

	inline Quat Slerp(const Quat& a, Quat b, float t)
	{
		float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
		if (d < 0) {
			b = { -b.w, -b.x, -b.y, -b.z };
			d = -d;
		}
		if (d > 0.9995f) {
			return Quat{ a.w + (b.w - a.w) * t, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t }.Normalized();
		}
		const float th = std::acos(d);
		const float s = std::sin(th);
		const float wa = std::sin((1 - t) * th) / s;
		const float wb = std::sin(t * th) / s;
		return Quat{ a.w * wa + b.w * wb, a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb }.Normalized();
	}
}
