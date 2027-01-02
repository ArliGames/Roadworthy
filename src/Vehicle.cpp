#include "Vehicle.h"

#include <algorithm>
#include <cmath>

namespace Moto
{
	namespace
	{
		constexpr float kPi = 3.14159265358979f;

		float Clamp(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }
	}

	void Vehicle::Configure(const Settings& a_settings)
	{
		_s = a_settings;

		const float m = _s.mass;
		const float w = _s.width, l = _s.length, h = _s.height;
		const float ixx = m / 12.0f * (l * l + h * h);
		const float iyy = m / 12.0f * (w * w + h * h);
		const float izz = m / 12.0f * (w * w + l * l);
		_inertiaBody = Mat3::Diag(ixx, iyy, izz);
		_invInertiaBody = Mat3::Diag(1.0f / ixx, 1.0f / iyy, 1.0f / izz);

		const float z = -_s.height * 0.5f;
		if (_s.wheels == 2) {
			_numWheels = 2;
			_mount[0] = { 0.0f, _s.frontWheelY, z };  // front (steers)
			_mount[1] = { 0.0f, _s.rearWheelY, z };   // rear
		} else {
			_numWheels = 4;
			const float tx = _s.track * 0.5f;
			const float wy = _s.wheelbase * 0.5f;
			_mount[0] = { -tx, wy, z };   // front left
			_mount[1] = { tx, wy, z };    // front right
			_mount[2] = { -tx, -wy, z };  // rear left
			_mount[3] = { tx, -wy, z };   // rear right
		}
	}

	void Vehicle::Reset(const Vec3& a_pos, float a_bodyYaw)
	{
		ResetTo(a_pos, Quat::AxisAngle({ 0, 0, 1 }, a_bodyYaw));
	}

	void Vehicle::LiftTo(float a_z)
	{
		_cur.pos.z = a_z;
		_prev.pos.z = a_z;
		if (_cur.vel.z < 0.0f) {
			_cur.vel.z = 0.0f;
		}
		_noContactTime = 0.0f;
		_lastContactZ = a_z;
	}

	bool Vehicle::IsResting() const
	{
		return _contacts >= std::min(_numWheels, 3) && _cur.vel.Length() < 0.05f && _cur.angVel.Length() < 0.05f;
	}

	void Vehicle::ResetTo(const Vec3& a_pos, const Quat& a_rot)
	{
		_cur = {};
		_cur.pos = a_pos;
		_cur.rot = a_rot.Normalized();
		_lastContactZ = a_pos.z;
		_prev = _cur;
		_accum = 0.0f;
		_alpha = 1.0f;
		_steer = 0.0f;
		_steerAngle = 0.0f;
		_prevSteerAngle = 0.0f;
		_counterSteer = 0.0f;
		_spin = 0.0f;
		_held = false;
		_burnout = _rollFrom = 0.0f;
		_swing = 0.0f;
		_drift = _driftRate = 0.0f;
		_wasHeld = false;
		_lock = _locked = 0.0f;
		_wasLock = false;
		_standTilt = 0.0f;
		_standing = false;
		for (auto& c : _wheelComp) {
			c = -1.0f;
		}
		_contacts = 0;
		_near = 0;
		_lean = 0.0f;
		_gN = { 0.0f, 0.0f, 1.0f };
		_noContactTime = 0.0f;
		_hitTime = -1.0f;
		_hanging = 0.0f;
		_settled = false;
		_impactCount = 0;
	}

	int Vehicle::Advance(float a_frameDt, const DriveInput& a_input, const RayFn& a_ray, const NearFn& a_near)
	{
		const float h = 1.0f / _s.substepHz;
		_accum += Clamp(a_frameDt, 0.0f, 0.25f);

		int steps = 0;
		while (_accum >= h && steps < _s.maxSubsteps) {
			_prev = _cur;
			_prevSteerAngle = _steerAngle;  // build 103: drawn between the steps, as the body
			Step(h, a_input, a_ray, a_near);
			_accum -= h;
			++steps;
		}
		if (_accum >= h) {
			_accum = std::fmod(_accum, h);  // too slow to keep up: drop the backlog
		}
		_alpha = Clamp(_accum / h, 0.0f, 1.0f);
		return steps;
	}

	const char* Vehicle::SafetyProblem() const
	{
		const char* problem = StateProblem();
		return problem ? problem : FallingProblem();
	}

	const char* Vehicle::StateProblem() const
	{
		if (!_cur.pos.IsFinite() || !_cur.vel.IsFinite() || !_cur.angVel.IsFinite() || !_cur.rot.IsFinite()) {
			return "NaN in body state";
		}
		if (_cur.vel.Length() > _s.resetSpeed) {
			return "speed over limit";
		}
		return nullptr;
	}

	const char* Vehicle::FallingProblem() const
	{
		if (_noContactTime > _s.noContactResetSec) {
			return "no wheel contact for too long";
		}
		if (_cur.pos.z < _lastContactZ - 10.0f) {
			return "fell more than 10 m below the last ground contact";
		}
		return nullptr;
	}

	// ------------------------------------------------------------------ blows (build 55)
	// A crash is over in a few steps, but often not in one. What the first 0.15 s take away counts as one blow. Leaning on a wall
	// with full throttle takes away about 6 km/h in that time, every time: too little to do any harm.
	void Vehicle::NoteHit(const Vec3& a_change)
	{
		if (_hitTime < 0.0f) {
			_hit = {};
			_hitTime = 0.0f;
		}
		_hit += a_change;
	}

	void Vehicle::NoteImpact(Impact::Kind a_kind, float a_speed)
	{
		if (_settled && a_speed > 1.0f && _impactCount < static_cast<int>(std::size(_impacts))) {
			_impacts[_impactCount++] = { a_kind, a_speed };
		}
	}

	bool Vehicle::TakeImpact(Impact& a_out)
	{
		if (_impactCount == 0) {
			return false;
		}
		a_out = _impacts[0];
		std::copy(_impacts + 1, _impacts + _impactCount, _impacts);
		--_impactCount;
		return true;
	}

	float Vehicle::FullTurnRate() const
	{
		const float speed = _cur.vel.Length();
		const float reduce = 1.0f - (1.0f - _s.steerReduceTo) * Clamp(speed / std::max(_s.steerReduceSpeed, 0.1f), 0.0f, 1.0f);
		return std::min(speed * std::tan(_s.maxSteerDeg * _parts.steer * (kPi / 180.0f) * reduce) / std::max(_s.wheelbase, 0.1f), _s.maxYawRateDeg * (kPi / 180.0f));
	}

	float Vehicle::YawRateDeg() const { return _cur.angVel.z * (180.0f / kPi); }
	float Vehicle::RollDeg() const { return std::asin(Clamp(_cur.rot.ToMat3().Col(0).z, -1.0f, 1.0f)) * (180.0f / kPi); }
	float Vehicle::PitchDeg() const { return std::asin(Clamp(_cur.rot.ToMat3().Col(1).z, -1.0f, 1.0f)) * (180.0f / kPi); }

	// The body as spheres along the bike, as wide as the bike is there (the bars are the widest). Only what is taller
	// than the wheels can climb counts: they climb what their rays, which start rayStartAbove over the mounts, can
	// still find the top of. Anything taller used to be ridden straight through.
	int Vehicle::FindSolids(const NearFn& a_near, float a_h, const float (&a_ground)[kWheels], Solid (&a_out)[kMaxSolids]) const
	{
		struct Ball
		{
			float y, r;
		};
		static constexpr Ball kBalls[] = { { 1.16f, 0.22f }, { 0.80f, 0.30f }, { 0.42f, 0.40f }, { 0.0f, 0.50f }, { -0.45f, 0.35f }, { -0.80f, 0.27f }, { -1.06f, 0.25f } };
		constexpr float kTop = 0.65f;   // m above the climbing height: things higher up pass over the bars
		constexpr float kSink = 0.05f;  // m, the spheres reach this far below it, so a top edge just above it meets their side
		constexpr int   kPoints = 64;

		const Mat3  R = _cur.rot.ToMat3();
		const Vec3  fwd = R.Col(1), up = R.Col(2);
		const float climb = -_s.height * 0.5f + std::min(std::max(_s.stepMax - _s.floorClearance, 0.0f), std::max(_s.rayStartAbove, 0.05f));  // body Z

		// Height counts from the ground the wheels stand on. Going fast into steep stairs or landing hard, the body is
		// lower than that for a moment, and the next steps would look like a wall.
		const float standing = _s.restLength + _s.wheelRadius - _s.mass * _s.gravity / (_numWheels * _s.springK);  // mount above the ground
		float       low[2]{};                                                                                          // front, rear
		for (int i = 0; i < _numWheels; ++i) {
			float& l = low[_numWheels == 2 ? i : i / 2];
			l = std::max(l, a_ground[i] + standing - (_cur.pos + R * _mount[i]).z);
		}
		const float frontY = _mount[0].y, rearY = _mount[_numWheels - 1].y;

		int  count = 0;
		Vec3 points[kPoints];
		for (const auto& ball : kBalls) {
			const float base = climb + low[1] + (low[0] - low[1]) * Clamp((ball.y - rearY) / (frontY - rearY), 0.0f, 1.0f);
			const Vec3  rise = up * (base + ball.r - kSink);
			const Vec3  offset = fwd * ball.y + rise;
			const Vec3  centre = _cur.pos + offset;
			const float reach = (_cur.vel.Length() + _cur.angVel.Length() * offset.Length()) * a_h + 0.03f;  // as far as it can get in this step
			const int   n = a_near(centre, ball.r + reach, points, kPoints);
			Solid       found[kPoints];
			Vec3        at[kPoints];
			int         m = 0;
			for (int i = 0; i < n; ++i) {
				const Vec3  d = centre - points[i];
				const float dist = d.Length();
				const float height = VMath::Dot(points[i] - _cur.pos, up) - base;
				if (dist < 1e-3f || height < 0.0f || height > kTop) {
					continue;
				}
				const Vec3  flat{ d.x, d.y, 0.0f };
				const float share = flat.Length() / dist;  // how much of the way to it is horizontal
				if (share < 0.3f) {
					continue;  // above or below, not beside
				}
				const Vec3 normal = flat.Normalized();
				if (VMath::Dot(_cur.pos + rise - points[i], normal) <= 0.0f) {
					continue;  // the bike's middle is on the other side: this end has already been through, let it back out
				}
				const float gap = (dist - ball.r) / share;
				found[m] = { Vec3{ offset.x, offset.y, 0.0f } - normal * ball.r, normal, gap };
				at[m++] = points[i];
			}
			// Nearest first. A wall is many triangles: what lies in or behind the plane of a nearer one can't be hit
			// separately (without this the bike catches on the seams of a flat wall it slides along).
			for (int kept = count; m > 0;) {
				int best = 0;
				for (int i = 1; i < m; ++i) {
					if (found[i].gap < found[best].gap) {
						best = i;
					}
				}
				const Solid s = found[best];
				const Vec3  p = at[best];
				if (count == kMaxSolids) {
					return count;
				}
				a_out[count++] = s;
				int left = 0;
				for (int i = 0; i < m; ++i) {
					if (i != best && VMath::Dot(at[i] - p, s.normal) > 0.01f) {
						found[left] = found[i];
						at[left++] = at[i];
					}
				}
				m = left;
				if (count - kept >= 6) {
					break;
				}
			}
		}
		return count;
	}

	// Takes away only the speed that would carry the body into something solid, at the spot that touches: head-on it
	// stops, at an angle it is turned and slides along. Nothing bounces.
	void Vehicle::StopAtSolids(const Solid* a_solids, int a_count, float a_h)
	{
		const float invM = 1.0f / _s.mass;
		const float invI = _invInertiaBody.Col(2).z;
		float       push[kMaxSolids]{};
		float       hardest = 0.0f;
		const Vec3  before = _cur.vel;
		for (int round = 0; round < 10; ++round) {
			for (int i = 0; i < a_count; ++i) {
				const auto& c = a_solids[i];
				const float lever = c.arm.x * c.normal.y - c.arm.y * c.normal.x;
				const float speed = VMath::Dot(_cur.vel, c.normal) + _cur.angVel.z * lever;
				const float most = -std::max(c.gap, 0.0f) / a_h;
				const float had = push[i];
				push[i] = std::max(0.0f, had + (most - speed) / (invM + lever * lever * invI));
				const float change = push[i] - had;
				_cur.vel += c.normal * (change * invM);
				_cur.angVel.z += lever * change * invI;
				hardest = std::max(hardest, push[i] * (invM + lever * lever * invI));
			}
		}
		if (hardest > 0.0f) {
			++_stats.bumps;
			_stats.maxBump = std::max(_stats.maxBump, hardest);
			NoteHit(_cur.vel - before);
		}
		// already overlapping (parked against a wall, or a door opened into the bike): slide out slowly
		for (int i = 0; i < a_count; ++i) {
			const float deep = -a_solids[i].gap - 0.01f;
			if (deep > 0.0f) {
				_cur.pos += a_solids[i].normal * std::min(deep, 0.5f * a_h);
				_stats.maxOverlap = std::max(_stats.maxOverlap, deep + 0.01f);
			}
		}
	}

	// Raycast suspension with arcade assists:
	//  - soft springs that keep the wheels on the ground, a probe a bit past full droop
	//  - hard floor (body bottom never sinks into the ground), continuous fall check, lift if below the world
	//  - grip and turn rate driven towards a bicycle model, self-righting, roll/pitch limits
	void Vehicle::Step(float a_h, const DriveInput& a_input, const RayFn& a_ray, const NearFn& a_near)
	{
		constexpr float kDeg = kPi / 180.0f;
		const Vec3      worldUp{ 0, 0, 1 };

		++_stats.steps;
		Mat3       R = _cur.rot.ToMat3();
		const Mat3 invIw = R * _invInertiaBody * R.Transposed();
		const Vec3 right = R.Col(0);
		const Vec3 fwd = R.Col(1);
		const Vec3 up = R.Col(2);

		// steering: smooth towards input, reduce with speed
		const float target = Clamp(a_input.steer, -1.0f, 1.0f);
		const float maxDelta = _s.steerRate * a_h;
		_steer += Clamp(target - _steer, -maxDelta, maxDelta);
		const float speed = _cur.vel.Length();
		const float reduce = 1.0f - (1.0f - _s.steerReduceTo) * Clamp(speed / std::max(_s.steerReduceSpeed, 0.1f), 0.0f, 1.0f);
		const float steerAngle = _steer * _s.maxSteerDeg * _parts.steer * kDeg * reduce;
		_steerAngle = steerAngle;

		// Build 202, the hand brake (Arli: "Sounds right"; PROGRESS.md section 6): one button for it and the drift, as in Days Gone. Held, the
		// rear wheel is locked: it slides, so the tail steps out to where the steering says, only the front tyre still turns the bike, and it
		// slows down half as hard as with the brake. Let go, the tyre grips and the bike goes where its nose points. Without the button _lock is
		// 0 and every line below is as before, number for number.
		const bool rearBrake = _s.handBrakeEnabled && a_input.rearBrake && !a_input.handbrake;
		_lock = rearBrake ? std::min(_lock + a_h / 0.1f, 1.0f) : std::max(_lock - a_h / 0.15f, 0.0f);
		_locked = 0.0f;
		const bool letGo = _wasLock && !rearBrake;
		_wasLock = rearBrake;

		Vec3 force{ 0, 0, -_s.mass * _s.gravity };
		Vec3 torque{};

		const float rayLen = _s.restLength + _s.wheelRadius;  // mount to ground at full droop
		const float reach = rayLen + std::max(_s.probeExtra, 0.0f);
		const float above = std::max(_s.rayStartAbove, 0.05f);
		const float tyreShare = 1.0f - _s.assist;
		const float mu = _s.mu * _parts.grip;

		float counterAim = _lock > 0.0f ? _counterSteer : 0.0f;  // build 204: with no tyre on the ground the bars stay as they are

		int   contacts = 0;
		int   nearCount = 0;
		float totalLoad = 0.0f;
		Vec3  nSum{};
		float falling = 0.0f;   // m/s the body moves into the ground under the wheels that touch it
		float floorPen = 0.0f;  // how far the lowest-clearance wheel is below the hard floor (vertical)
		Vec3  wallDirs[kWheels];
		int   walls = 0;
		float ground[kWheels]{ kNoGround, kNoGround, kNoGround, kNoGround };

		for (int i = 0; i < _numWheels; ++i) {
			const bool front = _numWheels == 2 ? i == 0 : i < 2;
			const Vec3 r = R * _mount[i];
			const Vec3 p = _cur.pos + r;
			const Vec3 end = p - up * reach;

			++_stats.wheelRays;
			_wheelComp[i] = -1.0f;
			RayHit hit = a_ray(p + up * above, end);
			if (!hit.hit) {
				// the mount may be deeper in the ground than the ray start: try again from well above
				hit = a_ray(p + worldUp * 1.5f, end);
				if (hit.hit && hit.normal.z > 0.5f) {
					++_stats.highStartHits;
				} else {
					hit.hit = false;
				}
			}
			if (!hit.hit) {
				++_stats.wheelMisses;
				continue;
			}

			const Vec3  n = hit.normal.Length() > 0.5f ? hit.normal.Normalized() : worldUp;
			const float d = VMath::Dot(p - hit.point, up);  // mount height above the ground along body up
			++nearCount;
			nSum += n;

			// hard floor, measured vertically: climb what fits, treat the rest as a wall
			const float pen = _s.floorClearance - (p.z - hit.point.z);
			if (pen > _s.stepMax) {
				Vec3 dir{ r.x, r.y, 0.0f };
				if (dir.Length() > 0.05f) {
					wallDirs[walls++] = dir.Normalized();
				}
				continue;  // the top of a wall is not ground for this wheel (its spring would launch the crate)
			} else if (pen > floorPen) {
				floorPen = pen;
			}
			ground[i] = hit.point.z;
			if (d > rayLen) {
				continue;  // ground is close but the wheel hangs free
			}
			++contacts;

			falling = std::max(falling, -VMath::Dot(_cur.vel, n.z > 0.7f ? n : worldUp));
			const float compression = std::max(rayLen - d, 0.0f);
			_wheelComp[i] = compression;
			const Vec3  vp = _cur.vel + VMath::Cross(_cur.angVel, r);
			const float closing = -VMath::Dot(vp, n);  // > 0 when moving into the ground
			float       fn = _s.springK * compression + _s.damperC * closing;
			fn = Clamp(fn, 0.0f, _s.mass * _s.gravity * 4.0f);
			totalLoad += fn;
			Vec3 wheelForce = n * fn;

			// per-tyre sideways grip (the share the assists don't handle)
			if (tyreShare > 0.0f) {
				Vec3 wheelFwd = fwd;
				if (front) {
					wheelFwd = fwd * std::cos(steerAngle) - right * std::sin(steerAngle);  // + steer turns left
				}
				Vec3 f = wheelFwd - n * VMath::Dot(wheelFwd, n);
				f = f.Length() > 0.1f ? f.Normalized() : fwd;
				const Vec3 lat = VMath::Cross(n, f).Normalized();
				const float fLat = Clamp(-_s.corneringStiffness * VMath::Dot(vp, lat), -mu * fn, mu * fn) * tyreShare * (front ? 1.0f : 1.0f - _lock);
				wheelForce += lat * fLat;
			}

			force += wheelForce;
			torque += VMath::Cross(r, wheelForce);
		}

		_contacts = contacts;
		_near = nearCount;
		_noContactTime = nearCount > 0 ? 0.0f : _noContactTime + a_h;
		if (contacts == 0) {
			_hanging += a_h;
		} else {
			if (_hanging > 0.15f) {
				NoteImpact(Impact::kLanding, falling);
			}
			_hanging = 0.0f;
			_settled = true;
		}
		if (nearCount > 0) {
			_lastContactZ = _cur.pos.z;
		}
		// Terrain triangle normals jump around from frame to frame on grass and broken road. The steering
		// assist turns about this axis and the balance used to aim at it, so noise here shook the bike.
		// Smooth it (two wheels).
		const Vec3 rawN = nearCount > 0 && nSum.Length() > 0.1f ? nSum.Normalized() : worldUp;
		if (_numWheels == 2 && _s.normalSmoothing > 0.0f) {
			_gN = (_gN + (rawN - _gN) * std::min(1.0f, _s.normalSmoothing * a_h)).Normalized();
		} else {
			_gN = rawN;
		}
		const Vec3 gN = _gN;

		// hard floor: lift straight up (never push backwards, which trapped the crate on a broken
		// road in build 2), quickly enough to stop sinking and smoothly enough to climb a step
		if (floorPen > 0.0f) {
			_cur.pos.z += std::min(floorPen, std::max(0.05f, _s.stepLiftRate * a_h));
			_cur.vel.z = std::max(_cur.vel.z, 0.0f);
			++_stats.floorPushes;
		}
		// too tall to climb: stop moving into it (backing away still works; the holotape's recovery always frees it)
		for (int i = 0; i < walls; ++i) {
			const float into = VMath::Dot(_cur.vel, wallDirs[i]);
			if (into > 0.0f) {
				_cur.vel -= wallDirs[i] * into;
				NoteHit(wallDirs[i] * -into);
			}
			++_stats.walls;
		}

		// what is solid beside the body (a parked bike that stands still can't run into anything)
		Solid     solids[kMaxSolids];
		const int solidCount = a_near && !(a_input.handbrake && speed < 0.05f) ? FindSolids(a_near, a_h, ground, solids) : 0;

		// air drag
		force -= _cur.vel * (_s.dragCoeff * speed);

		// integrate forces
		const Vec3 velBefore = _cur.vel;
		_cur.vel += force * (a_h / _s.mass);
		_cur.angVel += invIw * torque * a_h;

		// Build 139, water (Arli: "Build step 1"; PROGRESS.md section 6, 6b). Up to build 138 the wheels rode on its surface; now
		// they reach the bottom and the water holds the bike back, with the square of the speed and steeply with the depth: at
		// the axle it's a hindrance, over the engine a crawl. Along the ground no more than WaterMaxSlow, up and down on its own
		// (a bike too deep for its wheels sinks). Worked out from the speed after the step, so it can't overshoot. Dry: nothing here runs.
		if (const float depth = std::min(DepthUnder(a_input.water), 1.2f); depth > 0.0f) {
			const float flat = std::hypot(_cur.vel.x, _cur.vel.y);
			if (flat > 1e-4f) {
				const float c = _s.waterDrag * std::pow(depth, _s.waterDragPower) / _s.mass;
				const float slowed = std::max(flat / (1.0f + c * flat * a_h), flat - _s.waterMaxSlowMS2 * a_h);
				_cur.vel.x *= slowed / flat;
				_cur.vel.y *= slowed / flat;
			}
			const float sink = _s.waterSinkDrag * std::min(depth, 1.0f) / _s.mass;
			_cur.vel.z /= 1.0f + sink * std::fabs(_cur.vel.z) * a_h;
		}

		// ---- arcade assists (velocity level, so they can't overshoot)
		Vec3 gf = fwd - gN * VMath::Dot(fwd, gN);
		gf = gf.Length() > 0.1f ? gf.Normalized() : fwd;
		const Vec3 gl = VMath::Cross(gN, gf);  // left in the ground plane
		_longDemand = _sideSlide = 0.0f;
		bool  standing = false;
		float heldYaw = 0.0f;  // the turn rate the standing or held tyres allow

		// Brake and throttle together at a standstill: the front brake holds the bike while the engine revs, and from
		// half throttle the rear tyre spins. The normal drive, brake and reverse forces are off meanwhile. It stays held
		// until the brake is let go, so the bike doesn't reverse between two blips of the throttle.
		// Build 190 (Arli: the revs sank while braking with the throttle floored and only came up again, with the tyre spinning, once the
		// bike stood still): it begins while the bike still rolls. The front brake slows the bike, the rear wheel keeps turning: as fast
		// as when the brake came on (at least MaxKmh), going down to MaxKmh by the stop, so the tyre slips more and more. How far it is
		// on the way from riding to the burnout is _burnout, 0 to 1. The brake and the drive push the bike exactly as before.
		const bool braking = _s.spinEnabled && !a_input.handbrake && !rearBrake && a_input.brake > 0.2f;
		bool       released = false;  // build 121: L2 let go mid-burnout this step
		bool       rolling = false;   // build 190: braking with the throttle open, still rolling
		{
			const Vec3 v = _cur.vel - gN * VMath::Dot(_cur.vel, gN);
			_held = braking && contacts > 0 && (_held || (a_input.throttle > 0.0f && v.Length() < 0.7f));
			released = _wasHeld && !_held;
			_wasHeld = _held;

			// how fast the tyre turns: the bike's own driving force doesn't depend on it, so riding stays the same
			const float vF = VMath::Dot(_cur.vel, gf);
			float       want = 0.0f;
			const float from = Clamp(_s.spinFromThrottle, 0.0f, 0.95f);
			const float open = Clamp((a_input.throttle - from) / (1.0f - from), 0.0f, 1.0f);
			const float most = _s.spinMaxKmh / 3.6f;
			rolling = braking && !_held && contacts > 0 && a_input.power && a_input.throttle > 0.0f && vF > -0.5f;
			_rollFrom = rolling ? std::max({ _rollFrom, vF, most, 0.1f }) : 0.0f;
			_burnout = _held ? 1.0f : rolling ? 1.0f - Clamp(vF / _rollFrom, 0.0f, 1.0f) : 0.0f;
			if (_held) {
				want = most * open;
			} else if (rolling) {
				want = std::max(0.0f, (_rollFrom + (most - _rollFrom) * _burnout) * open - std::max(vF, 0.0f));
			} else if (rearBrake) {
				// build 202: the engine keeps the tyre turning against the hand brake, and the slide going, as long as the bike rolls
				const float rolls = Clamp((vF - 1.0f) / 2.0f, 0.0f, 1.0f);
				const float gas = a_input.power ? Clamp(a_input.throttle / 0.3f, 0.0f, 1.0f) * rolls : 0.0f;
				want = _s.spinEnabled && contacts > 0 ? gas * a_input.throttle * _s.tailOutSpinMS : 0.0f;
				_locked = _lock * (1.0f - gas);
			} else if (_s.spinEnabled && contacts > 0 && a_input.throttle > 0.9f && a_input.brake <= 0.0f && vF > -0.5f) {
				want = std::max(0.0f, (a_input.loose ? _s.spinLooseKmh : _s.spinRoadKmh) / 3.6f - std::max(vF, 0.0f));
			}
			_spin += (want - _spin) * std::min(1.0f, 7.0f * a_h);
			if (want == 0.0f && _spin < 0.05f) {
				_spin = 0.0f;
			}
			if (!_held) {
				_swing = VMath::Dot(_cur.angVel, gN);  // where the swing starts from
			}
		}
		if (_held) {
			// the bike turns about the front tyre; the spinning rear tyre has no sideways grip and is steered round
			const float budget = mu * totalLoad / _s.mass * a_h;
			const float share = Clamp(_spin * 3.6f / std::max(_s.spinMaxKmh, 1.0f), 0.0f, 1.0f);
			const float wantYaw = target * share * _s.spinSwingDeg * kDeg;  // the stick itself: the bars turn too slowly for a flick
			_swing += (wantYaw - _swing) * std::min(1.0f, 5.0f * a_h);
			// the front tyre stays where it is, so something solid beside the tail stops the swing itself
			for (int i = 0; i < solidCount; ++i) {
				const Vec3  arm = solids[i].arm - Vec3{ fwd.x, fwd.y, 0.0f } * _mount[0].y;  // from the front tyre
				const float towards = -(arm.x * solids[i].normal.y - arm.y * solids[i].normal.x);
				const float most = std::max(solids[i].gap, 0.0f) / a_h;
				if (_swing * towards > most) {
					_swing = most / towards;
				}
			}
			heldYaw = _swing;
			_drift = _driftRate = 0.0f;  // build 121: the swing itself is the tail out here
			_cur.angVel += gN * (heldYaw - VMath::Dot(_cur.angVel, gN));
			_cur.vel += gf * Clamp(-VMath::Dot(_cur.vel, gf), -budget, budget) +
						gl * Clamp(-heldYaw * _mount[0].y - VMath::Dot(_cur.vel, gl), -budget, budget);
		} else if (contacts > 0) {
			const float grip = std::min(1.0f, contacts / 2.0f);
			const float budget = mu * totalLoad / _s.mass * a_h;  // max velocity change this step
			const float vF = VMath::Dot(_cur.vel, gf);
			const float vL = VMath::Dot(_cur.vel, gl);
			const float maxSpeed = _s.maxSpeedKmh * _parts.topSpeed / 3.6f;

			// longitudinal: drive, brake, reverse, rolling resistance, handbrake
			float fLong = 0.0f;
			if (a_input.throttle > 0.0f) {
				if (vF > -0.5f) {
					fLong += a_input.throttle * _s.maxDriveForce * _parts.drive * std::max(0.0f, 1.0f - std::fabs(vF) / maxSpeed) *
							 (1.0f - _lock * (1.0f - Clamp((vF - 1.0f) / 2.0f, 0.0f, 1.0f)));  // build 202: standing, the hand brake holds it
				} else {
					fLong += a_input.throttle * _s.brakeForce;  // rolling backwards: throttle brakes first
				}
			}
			if (a_input.brake > 0.0f) {
				if (vF > 0.5f) {
					fLong -= a_input.brake * _s.brakeForce;
				} else if (!a_input.power || rearBrake || (braking && a_input.throttle > 0.0f)) {
					fLong -= a_input.brake * _s.brakeForce * Clamp(vF / 0.5f, -1.0f, 1.0f);  // both pressed, or no power: a brake, not reverse
				} else {
					fLong -= a_input.brake * _s.reverseForce * std::max(0.0f, 1.0f - std::fabs(vF) / (maxSpeed * 0.3f));
				}
			}
			// build 202: a locked tyre drags against the way it slides, not against the way the bike points: part of it is sideways
			const float drag = _lock * _s.handBrakeForce / std::max(std::hypot(vF, vL), 0.5f);  // N per m/s
			fLong -= drag * vF;
			fLong -= _s.rollingResistance * totalLoad * Clamp(vF / 0.3f, -1.0f, 1.0f);
			// Build 119, engine braking (Arli agreed, 2026-12-17): with the throttle closed the running engine holds the bike
			// back through the rear tyre, as a real one in gear does, so letting go slows it and the throttle alone sets the
			// speed. Stronger at low speed (a low gear), EngineBrakingAtTopSpeed of it at the top speed; below
			// EngineBrakingFadeKmh it fades out, so she rolls to a stop over a few metres rather than stopping dead. Rolling
			// forward only, not with the brake on (the brake is as before), not without power (a dead engine coasts, build 37).
			if (a_input.power && !a_input.handbrake && a_input.brake <= 0.0f && vF > 0.0f && _s.engineBrakeForce > 0.0f) {
				const float closed = Clamp(1.0f - a_input.throttle / std::max(_s.engineBrakeThrottle, 0.01f), 0.0f, 1.0f);
				const float atSpeed = 1.0f - (1.0f - _s.engineBrakeTopShare) * Clamp(vF / std::max(maxSpeed, 0.1f), 0.0f, 1.0f);
				const float fade = Clamp(vF / std::max(_s.engineBrakeFadeKmh / 3.6f, 0.1f), 0.0f, 1.0f);
				fLong -= _s.engineBrakeForce * closed * atSpeed * fade;
			}
			float dvF = Clamp(fLong / _s.mass * a_h, -budget, budget) * grip;
			_longDemand = std::fabs(fLong) / std::max(mu * _s.mass * _s.gravity, 1.0f);
			if (_locked > 0.5f && std::fabs(vF) > 0.5f) {
				_longDemand = std::max(_longDemand, 1.0f);  // build 202: the locked tyre skids (for the sound)
			}
			_sideSlide = std::fabs(vL);

			// Build 121, the tail steps out (Arli: "Build it"; PROGRESS.md section 6, 4d idea 3): while the rear tyre spins
			// (flooring it from low speed, letting go of L2 mid-burnout) it holds less sideways, so the tail may step out: the
			// nose goes further into the turn than the bike's path, by _drift. Its aim: by how hard the bike turns (all of it
			// from TailOutFullAtG sideways), as much as the tyre spins (all of it from TailOutSpinMS), up to TailOutMaxDeg on
			// dirt and TailOutHardGround of that on hard ground. It follows on a spring (TailOutHz, TailOutDamping), so it
			// steps out over about half a second and swings a little past straight as the tyre grips again. A swing on the
			// brake (build 34) carries on into it at letting go. The grip assist below then holds the sideways speed at the
			// drift angle instead of at none, and the turning assist turns the bike with it. Without spin it stays at 0 and
			// riding is as before, number for number.
			float driftL = 0.0f, driftYaw = 0.0f;
			if (_s.tailOutMaxDeg > 0.0f || _lock > 0.0f) {
				const float most = _s.maxYawRateDeg * kDeg;
				const float pathYaw = Clamp(vF * std::tan(steerAngle) / std::max(_s.wheelbase, 0.1f), -most, most);
				const float loss = Clamp(_spin / std::max(_s.tailOutSpinMS, 0.1f), 0.0f, 1.0f) * (a_input.loose ? 1.0f : _s.tailOutHardGround) *
								   (rolling ? _burnout : 1.0f);  // build 190: a tap of the brake in a turn, the throttle held, doesn't throw the tail out
				if (released && loss > 0.0f) {
					_driftRate = VMath::Dot(_cur.angVel, gN) - pathYaw;
					_drift = 0.0f;
				}
				const float side = Clamp(vF * pathYaw / std::max(_s.tailOutFullAtG * mu * _s.gravity, 0.1f), -1.0f, 1.0f);
				float aim = loss * _s.tailOutMaxDeg * kDeg * side;
				float w = 6.2831853f * std::max(_s.tailOutHz, 0.1f), damping = _s.tailOutDamping;
				if (rearBrake) {
					// build 202: with the rear wheel locked the steering itself says how far, all of it from 16 km/h; the keys are all or
					// nothing, so full steering is the most it goes
					aim = _steer * _s.handBrakeSlideDeg * kDeg * (a_input.loose ? 1.0f : _s.handBrakeSlideHardGround) * Clamp((vF - 1.5f) / 3.0f, 0.0f, 1.0f);
					w = 6.2831853f * std::max(_s.handBrakeSlideHz, 0.1f);
					damping = _s.handBrakeSlideDamping;
				} else if (letGo) {
					// the tyre grips: the nose stays where it points and the bike's path comes round to it (the grip below), but for what a
					// tyre still spinning holds out
					_drift = Clamp(_drift, -std::fabs(aim), std::fabs(aim));
					_driftRate = 0.0f;
				}
				_driftRate += (w * w * (aim - _drift) - 2.0f * damping * w * _driftRate) * a_h;
				_drift = Clamp(_drift + _driftRate * a_h, -1.0f, 1.0f);
				if (aim == 0.0f && std::fabs(_drift) < 1e-4f && std::fabs(_driftRate) < 1e-3f) {
					_drift = _driftRate = 0.0f;  // settled: exactly as without it again
				}
				driftYaw = _driftRate;
				driftL = -vF * std::tan(_drift);
			}

			// sideways: cancel a share of the slide each step, within the friction budget (build 121: down to the tail's drift)
			const float budgetL = _lock > 0.0f ? budget * (1.0f - _lock * (1.0f - Clamp(_s.handBrakeTurnG, 0.1f, 1.0f))) : budget;  // build 202: the front tyre alone
			float dvL = Clamp((driftL - vL) * std::min(1.0f, _s.gripRate * a_h), -budgetL, budgetL) * _s.assist * grip;
			dvL -= drag * vL / _s.mass * a_h * grip;  // build 202: 0 without the hand brake

			// Standing still: real friction takes up all of the push, as long as the tyres can hold it. (Everything
			// above only gets stronger with speed, so on any slope the bike slid until the two were equal and never
			// came to rest.) Parked, the wheels are locked. With the rider on and nothing pressed, the last bit of
			// speed is braked away gently and the brake held, like at a traffic light, unless the bike stands on a
			// slope of more than holdSlopeDeg nose to tail: there it rolls. With no power it stays put on any slope.
			constexpr float kStandMS = 0.5f, kStopMS2 = 1.5f;
			standing = a_input.handbrake || ((!a_input.power || rearBrake) && std::hypot(vF, vL) < kStandMS) ||
					   (a_input.throttle <= 0.0f && a_input.brake <= 0.0f && std::hypot(vF, vL) < kStandMS && std::fabs(fwd.z) <= std::sin(_s.holdSlopeDeg * kDeg));
			if (standing) {
				_locked = _lock;  // build 202
				_drift = _driftRate = 0.0f;
				driftYaw = 0.0f;
				const float wasF = VMath::Dot(velBefore, gf), wasL = VMath::Dot(velBefore, gl);
				const float wantF = a_input.handbrake ? 0.0f : wasF - Clamp(wasF, -kStopMS2 * a_h, kStopMS2 * a_h);
				const float wantL = wasL * (1.0f - std::min(1.0f, _s.gripRate * a_h));
				// worn tyres stand as firmly as good ones, or a bike left on a slope would start to slide
				const float hold = _s.mu * totalLoad / _s.mass * a_h;
				dvF = Clamp(wantF - vF, -hold, hold);
				dvL = Clamp(wantL - vL, -hold, hold);
			}
			counterAim = 0.0f;
			if (_lock > 0.0f && !standing) {
				// build 202: the bars are drawn turned towards where the bike goes, as a rider steers in a slide (only drawn: the physics has steerAngle)
				const float slip = std::atan2(vL, std::max(std::fabs(vF), 0.5f)) * Clamp(std::hypot(vF, vL) - 1.0f, 0.0f, 1.0f);
				const float most = _s.maxSteerDeg * kDeg;
				counterAim = Clamp(steerAngle + slip * _lock, -most, most) - steerAngle;
			}
			_cur.vel += gf * dvF + gl * dvL;

			// Build 120, the nose dips braking and lifts accelerating (Arli: "Build it at 50%"): the tyres' push or pull acts
			// where they touch the ground, below the body's middle, so it turns the body nose down (braking, engine braking)
			// or up (driving), and the springs answer it as they answer a bump. [Tyres] DiveAndSquat is the share of the real
			// effect: all of it would lift the rear more than this hardtail's drawn rear wheel can follow (3 cm), so its
			// tyre would show off the ground at the hardest braking; half keeps that under a centimetre. The force is the one
			// that acted this step (after the tyres' limit); none standing still or held on the brake (burnouts). It turns the
			// body about the level axis across it (gl), by the middle's height straight above the ground, as the springs' own
			// push answers it: about the bike's own side axis, which tilts with the lean, part of it turned the bike round
			// its upright axis, which the springs don't answer, and turns got up to 11 % tighter on the throttle (offline).
			if (!standing && _s.diveSquat > 0.0f) {
				float comp = 0.0f;
				int   n = 0;
				for (int i = 0; i < _numWheels; ++i) {
					if (_wheelComp[i] >= 0.0f) {
						comp += _wheelComp[i];
						++n;
					}
				}
				const float arm = _s.height * 0.5f + _s.restLength + _s.wheelRadius - (n ? comp / n : 0.0f);  // the middle above the ground
				const float height = arm * std::max(VMath::Dot(up, gN), 0.0f);
				const Vec3  pitch = gl * (-height * _s.mass * dvF / a_h * _s.diveSquat);  // braking (dvF < 0): nose down
				_cur.angVel += invIw * pitch * a_h;
			}

			// turn rate follows a bicycle model: yaw rate = speed * tan(steer) / wheelbase (standing tyres don't swivel)
			float maxYaw = _s.maxYawRateDeg * kDeg;
			if (_lock > 0.0f) {  // build 202: no faster than the front tyre can turn the path, or the tail would go on out by itself
				const float most = _s.handBrakeTurnG * 0.7f * mu * _s.gravity / std::max(std::hypot(vF, vL), 1.0f);  // 0.7: the rest holds the tail where it is
				maxYaw = std::min(maxYaw, most + (maxYaw - most) * (1.0f - _lock));
			}
			const float wantYaw = Clamp((standing ? vF + dvF : vF) * std::tan(steerAngle) / std::max(_s.wheelbase, 0.1f), -maxYaw, maxYaw) + driftYaw;
			const float yawRate = VMath::Dot(_cur.angVel, gN);
			_cur.angVel += gN * (standing ? wantYaw - yawRate : (wantYaw - yawRate) * std::min(1.0f, _s.yawResponse * a_h) * _s.assist * grip);
		}

		_standing = standing;  // build 160: told only, nothing here goes by it

		// Build 204: the bars turn into a slide only as fast as hands do. Up to 203 they were where the slide said at once: a hop of a single
		// step, a crash or a landing threw them up to 32 degrees over and back, her hands and upper body with them (the recorder's odd frames).
		if (_counterSteer != 0.0f || counterAim != 0.0f) {
			constexpr float kHandsDeg = 150.0f;  // a second (204: 240; build 205: calmer, as her upper body follows; an ordinary slide is steered the same)
			const float most = _s.maxSteerDeg * kDeg;
			_counterSteer += Clamp(counterAim - _counterSteer, -kHandsDeg * kDeg * a_h, kHandsDeg * kDeg * a_h);
			_steerAngle = Clamp(steerAngle + _counterSteer, -most, most);
		}

		// lean into turns (two wheels): target roll = atan(v^2 / (g R)) = atan(v * yawRate / g)
		if (_numWheels == 2) {
			float leanTarget = 0.0f;
			if (nearCount > 0) {
				const float vF = VMath::Dot(_cur.vel, gf);
				const float yawRate = VMath::Dot(_cur.angVel, gN) - _lock * _driftRate;  // build 202: the tail swinging out is no turn to lean into
				const float fade = Clamp((std::fabs(vF) - _s.leanMinSpeed) / std::max(_s.leanMinSpeed, 0.1f), 0.0f, 1.0f);
				const float maxLean = _s.maxLeanDeg * kDeg;
				leanTarget = Clamp(std::atan(vF * yawRate / std::max(_s.gravity, 0.1f)), -maxLean, maxLean) * fade;
			}
			_lean += (leanTarget - _lean) * std::min(1.0f, _s.leanRate * a_h);
		} else {
			_lean = 0.0f;
		}

		// self-righting towards the ground normal (world up in the air), with roll/pitch rate limits.
		// Two wheels: on the ground only roll is controlled (towards the lean); pitch follows the wheels.
		if (_numWheels == 2 && nearCount > 0) {
			// balance against gravity like a real bike, not the ground normal (a bike stays upright on a side slope)
			const Vec3  f = R.Col(1);
			Vec3        glH = VMath::Cross(worldUp, f);  // left, horizontal
			glH = glH.Length() > 0.1f ? glH.Normalized() : gl;
			const Vec3  balanceUp = (worldUp * (1.0f - _s.rollFollowGround) + gN * _s.rollFollowGround).Normalized();
			Vec3        tU = balanceUp * std::cos(_lean) + glH * std::sin(_lean);
			tU = tU.Normalized();
			const Vec3  err = VMath::Cross(up, tU);
			const float rollErr = VMath::Dot(err, f);  // sin of the roll error about the bike's forward axis
			const float rollOff = std::asin(Clamp(rollErr, -1.0f, 1.0f));
			// arcade balance: the roll rate is set directly (gravity cannot tip it), so it always settles on the lean target
			const float maxRate = _s.maxTiltRateDeg * kDeg;
			const float wantRate = Clamp(rollOff * _s.balanceRate, -maxRate, maxRate);
			const float rollRate = VMath::Dot(_cur.angVel, f);
			_cur.angVel += f * (wantRate - rollRate);
			if ((standing && SpeedMS() < 0.5f) || _held) {
				// the ground's normal isn't quite square to the bike, so balancing turned it a little every step
				_cur.angVel += gN * (heldYaw - VMath::Dot(_cur.angVel, gN));
			}
			_stats.maxRollRateDeg = std::max(_stats.maxRollRateDeg, std::fabs(wantRate) / kDeg);

			_stats.maxTiltDeg = std::max(_stats.maxTiltDeg, std::fabs(rollOff) / kDeg);
			const float maxTilt = _s.maxTiltDeg * kDeg;
			if (std::fabs(rollOff) > maxTilt) {
				// never fall over: rotate back to the limit and stop rolling further out
				const float back = rollOff - std::copysign(maxTilt, rollOff);
				_cur.rot = (Quat::AxisAngle(f, back) * _cur.rot).Normalized();
				const float c = VMath::Dot(_cur.angVel, f);
				if (c * rollOff < 0.0f) {
					_cur.angVel -= f * c;
				}
				++_stats.tiltClamps;
			}
		} else {
			const bool  grounded = nearCount >= 2;
			const Vec3  tU = grounded ? gN : worldUp;
			const float k = grounded ? 1.0f : _s.airUpright;
			const Vec3  err = VMath::Cross(up, tU);  // axis * sin(tilt)
			Vec3        wTilt = _cur.angVel - tU * VMath::Dot(_cur.angVel, tU);
			_cur.angVel += (err * _s.uprightK - wTilt * _s.uprightD) * (k * a_h);

			wTilt = _cur.angVel - tU * VMath::Dot(_cur.angVel, tU);
			const float maxRate = _s.maxTiltRateDeg * kDeg;
			const float rate = wTilt.Length();
			if (rate > maxRate) {
				_cur.angVel -= wTilt * (1.0f - maxRate / rate);
			}
			_stats.maxRollRateDeg = std::max(_stats.maxRollRateDeg, std::min(rate, maxRate) / kDeg);

			const float tilt = std::acos(Clamp(VMath::Dot(up, tU), -1.0f, 1.0f));
			_stats.maxTiltDeg = std::max(_stats.maxTiltDeg, tilt / kDeg);
			const float maxTilt = _s.maxTiltDeg * kDeg;
			if (grounded && tilt > maxTilt && err.Length() > 1e-4f) {
				const Vec3 axis = err.Normalized();
				_cur.rot = (Quat::AxisAngle(axis, tilt - maxTilt) * _cur.rot).Normalized();
				const float c = VMath::Dot(_cur.angVel, axis);
				if (c < 0.0f) {
					_cur.angVel -= axis * c;
				}
				++_stats.tiltClamps;
			}
		}

		_cur.vel *= std::max(0.0f, 1.0f - _s.linearDamping * a_h);
		_cur.angVel *= std::max(0.0f, 1.0f - _s.angularDamping * a_h);
		_stats.maxYawRateDeg = std::max(_stats.maxYawRateDeg, std::fabs(_cur.angVel.z) / kDeg);

		const Vec3 oldPos = _cur.pos;
		if (solidCount > 0) {
			StopAtSolids(solids, solidCount, a_h);
		}
		if (_hitTime >= 0.0f && (_hitTime += a_h) >= 0.15f) {
			_hitTime = -1.0f;
			const float size = _hit.Length();
			const float along = size > 0.0f ? VMath::Dot(_hit, fwd) / size : 0.0f;  // -1: pushed straight back
			NoteImpact(along < -0.6f ? Impact::kFront : along > 0.6f ? Impact::kRear : Impact::kSide, size);
		}
		_cur.pos += _cur.vel * a_h;
		_cur.rot = _cur.rot.Integrated(_cur.angVel, a_h);

		// ---- falling through: only checked while no wheel sees the ground
		if (nearCount == 0) {
			const float bottom = _s.height * 0.5f;
			// continuous check: did the body cross a surface during this step?
			const auto sweep = a_ray(oldPos + worldUp * 0.1f, _cur.pos - worldUp * (bottom + _s.floorClearance));
			if (sweep.hit && sweep.normal.z > 0.3f) {
				_cur.pos = sweep.point + worldUp * (bottom + _s.floorClearance + 0.05f);
				const Vec3  n = sweep.normal.Normalized();
				const float vn = VMath::Dot(_cur.vel, n);
				if (vn < 0.0f) {
					_cur.vel -= n * vn;
				}
				++_stats.sweepCatches;
			} else if (_noContactTime > 0.15f && (_stats.steps % 6) == 0) {
				// nothing below at all: we may already be under the world
				const auto below = a_ray(_cur.pos, _cur.pos - worldUp * 60.0f);
				if (!below.hit) {
					const auto top = a_ray(_cur.pos + worldUp * 8.0f, _cur.pos - worldUp * bottom);
					if (top.hit && top.normal.z > 0.3f) {
						_cur.pos = top.point + worldUp * RideHeight();
						_prev.pos = _cur.pos;
						_cur.vel.z = std::max(_cur.vel.z, 0.0f);
						_noContactTime = 0.0f;
						++_stats.lifts;
					}
				}
			}
		}
	}
}
