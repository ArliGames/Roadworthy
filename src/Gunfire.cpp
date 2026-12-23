#include "Gunfire.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <type_traits>
#include <utility>

namespace Gunfire
{
	namespace
	{
		std::atomic<std::uint32_t> g_bike{ 0 };  // its handle while it's parked; 0 = there's nothing to hit
		std::atomic<bool>          g_riding{ false };

		// The game may work on its projectiles on its helper threads; Driver.cpp takes the hits on the main thread.
		constexpr std::size_t kMost = 256;  // far more than can come together between two frames
		std::mutex            g_lock;
		std::vector<Hit>      g_hits;

		void Add(const Hit& a_hit)
		{
			const std::scoped_lock lock{ g_lock };
			if (g_hits.size() < kMost) {
				g_hits.push_back(a_hit);
			}
		}

		std::uint32_t Number(RE::ObjectRefHandle a_handle) { return a_handle.get_handle(); }

		float Length(const RE::NiPoint3& a_v) { return std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y + a_v.z * a_v.z); }

		// what is read here, against what the game's code uses
		static_assert(offsetof(RE::Projectile, impacts) == 0x110 && offsetof(RE::Projectile, movementDirection) == 0x180 && offsetof(RE::Projectile, velocity) == 0x18C &&
					  offsetof(RE::Projectile, weaponSource) == 0x238 && offsetof(RE::Projectile::ImpactData, collidee) == 0x20 && offsetof(RE::Projectile::ImpactData, processed) == 0x58);
		static_assert(offsetof(RE::Explosion, innerRadius) == 0x538 && offsetof(RE::Explosion, outerRadius) == 0x53C && offsetof(RE::Explosion, targetList) == 0x548 &&
					  offsetof(RE::Explosion, closestPointNormal) == 0x5E0 && offsetof(RE::Explosion, flags) == 0x5F8);
		static_assert(offsetof(RE::HitData, impactData) == 0x00 && offsetof(RE::HitData, target) == 0x44 && offsetof(RE::HitData, totalDamage) == 0x94 && offsetof(RE::TESHitEvent, usesHitData) == 0x100);

		// ------------------------------------------------------------------ bullets
		// Projectile::ProcessImpacts goes through a projectile's list of what it has run into and does to each what there is to do,
		// once: then the entry is marked. A projectile that has the bike in an entry that gets marked has hit it.

		// what the game takes itself for a shot at something that can break (E44930)
		float DamageOf(RE::Projectile* a_shot)
		{
			static REL::Relocation<float (*)(RE::Projectile*)>                     all{ REL::ID(2236995) };      // with energy damage; a pellet has its share
			static REL::Relocation<float (*)(RE::Projectile*, RE::TESObjectREFR*)> distance{ REL::ID(2236994) };  // less when it has flown far, by the weapon's range
			return a_shot->weaponSource.object ? all(a_shot) * distance(a_shot, nullptr) : all(a_shot);
		}

		RE::NiPoint3 WayOf(const RE::Projectile* a_shot, const RE::NiPoint3& a_normal)
		{
			for (const auto& v : { a_shot->movementDirection, a_shot->velocity }) {
				if (const float length = Length(v); length > 1e-3f && std::isfinite(length)) {
					return v;
				}
			}
			return { -a_normal.x, -a_normal.y, -a_normal.z };
		}

		using ProcessFn = bool (*)(RE::Projectile*);
		constexpr std::size_t         kTypes = 6;
		std::array<ProcessFn, kTypes> g_process{};

		template <std::size_t N>
		bool ProcessImpactsHook(RE::Projectile* a_this)
		{
			const auto  bike = g_bike.load();
			auto&       impacts = a_this->impacts;
			std::size_t entry = impacts.size();
			Hit         hit;
			if (bike) {
				for (std::size_t i = 0; i < impacts.size(); ++i) {
					if (const auto& in = impacts[static_cast<std::uint32_t>(i)]; !in.processed && Number(in.collidee) == bike) {
						entry = i;
						hit.at = in.location;
						hit.way = WayOf(a_this, in.normal);
						hit.damage = DamageOf(a_this);
						hit.from = a_this->weaponSource.object ? a_this->weaponSource.object->GetFormID() : 0;
						break;
					}
				}
			}
			const bool looked = entry < impacts.size();
			const bool out = g_process[N](a_this);
			if (looked && entry < impacts.size() && impacts[static_cast<std::uint32_t>(entry)].processed && hit.damage > 0.0f) {
				Add(hit);
			}
			return out;
		}

		// ------------------------------------------------------------------ explosions
		// An explosion finds what is near it, and some frames later, in one go, does to each what there is to do (ProcessTargets). Right
		// after that its list is read here. How much arrives is worked out the way the game does it there.

		float Reaching(const RE::Explosion* a_blast, float a_distance)  // 6CC460
		{
			const float inner = a_blast->innerRadius, outer = a_blast->outerRadius;
			if (a_distance <= inner) {
				return 1.0f;
			}
			const float far = a_distance < outer ? (a_distance - inner) / (outer - inner) : 1.0f;
			return 1.0f - far * far;
		}

		// is nothing solid in between?
		bool Open(RE::Explosion* a_blast, RE::TESObjectREFR* a_ref)
		{
			const auto base = static_cast<const RE::BGSExplosion*>(a_blast->data.objectReference);
			if (!base || base->data.flags & (1u << 4)) {  // the explosion's own "ignore line of sight"
				return true;
			}
			using func_t = bool (*)(RE::Explosion*, const RE::NiPoint3A*, RE::TESObjectREFR*, const RE::NiPoint3A*, const RE::NiPoint3A*, std::uint32_t*);
			static REL::Relocation<func_t> seen{ REL::ID(2236667) };
			std::uint32_t                  what[2]{};
			return seen(a_blast, &a_blast->data.location, a_ref, &a_ref->data.location, &a_blast->closestPointNormal, what);
		}

		using ExplosionFn = void (*)(RE::Explosion*, float);
		ExplosionFn g_explosion = nullptr;

		void ExplosionUpdateHook(RE::Explosion* a_this, float a_delta)
		{
			constexpr auto kDone = RE::Explosion::Flags::kTargetsProcessed;
			const bool     before = a_this->flags.any(kDone);
			g_explosion(a_this, a_delta);
			const auto bike = g_bike.load();
			if (before || !bike || !a_this->flags.any(kDone)) {
				return;
			}
			for (const auto target : a_this->targetList) {
				if (!target || Number(target->ref) != bike) {
					continue;
				}
				const auto ref = target->ref.get();
				if (!ref) {
					break;
				}
				const float square = target->hitFromExplosionSqrLen;
				const float distance = square < std::numeric_limits<float>::max() ? std::sqrt(square) : a_this->data.location.GetDistance(ref->data.location);
				const float damage = a_this->GetDamage() * Reaching(a_this, distance);
				const auto  from = a_this->data.objectReference ? a_this->data.objectReference->GetFormID() : 0;
				if (damage > 0.0f && Open(a_this, ref.get())) {
					Add({ Hit::kExplosion, a_this->data.location, {}, damage, from });
				} else {
					REX::INFO("hit: none from explosion {:08X}, {:.0f} away (it reaches {:.0f}){}", from, distance, a_this->outerRadius, damage > 0.0f ? ": something solid in between" : "");
				}
				break;
			}
		}

		// ------------------------------------------------------------------ hits on her
		// Actor::DoHitMe tells the game's listeners about a hit, with everything that is known about it, before it hurts.
		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				const auto& data = a_event.hitData;
				if (!g_riding || !a_event.usesHitData || !(data.totalDamage > 0.0f)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto player = RE::PlayerCharacter::GetSingleton();
				if (!player || data.target.get().get() != player) {
					return RE::BSEventNotifyControl::kContinue;
				}
				struct Impact  // DamageImpactData
				{
					RE::NiPoint3A at, normal, way;
				};
				const auto& impact = reinterpret_cast<const Impact&>(data.impactData);
				const auto  kind = data.flags.any(RE::HitData::Flag::kExplosion) ? Hit::kExplosionOnHer : Hit::kOnHer;
				Hit         hit{ kind, impact.at, impact.way, data.totalDamage, data.weapon.object ? data.weapon.object->GetFormID() : 0 };
				// a blow with a weapon or a fist has no place of its own: then it's where she is, from where the other one is
				if (!(hit.at.GetDistance(player->data.location) < 300.0f)) {
					hit.at = player->data.location;
					hit.at.z += 60.0f;
					hit.way = {};
					if (const auto who = data.aggressor.get()) {
						hit.way = hit.at - who->data.location;
						hit.way.z = 0.0f;
					}
				}
				Add(hit);
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Install()
	{
		const auto hook = [&]<std::size_t N>(std::integral_constant<std::size_t, N>, REL::ID a_table) {
			REL::Relocation<std::uintptr_t> table{ a_table };
			g_process[N] = reinterpret_cast<ProcessFn>(table.write_vfunc(0xD0, reinterpret_cast<std::uintptr_t>(&ProcessImpactsHook<N>)));
		};
		hook(std::integral_constant<std::size_t, 0>{}, RE::VTABLE::MissileProjectile[0]);  // most bullets
		hook(std::integral_constant<std::size_t, 1>{}, RE::VTABLE::BeamProjectile[0]);
		hook(std::integral_constant<std::size_t, 2>{}, RE::VTABLE::GrenadeProjectile[0]);
		hook(std::integral_constant<std::size_t, 3>{}, RE::VTABLE::ArrowProjectile[0]);
		hook(std::integral_constant<std::size_t, 4>{}, RE::VTABLE::FlameProjectile[0]);
		hook(std::integral_constant<std::size_t, 5>{}, RE::VTABLE::ConeProjectile[0]);
		REL::Relocation<std::uintptr_t> table{ RE::VTABLE::Explosion[0] };
		g_explosion = reinterpret_cast<ExplosionFn>(table.write_vfunc(0xC7, reinterpret_cast<std::uintptr_t>(&ExplosionUpdateHook)));
		REX::INFO("hooked the projectiles' vfunc 0xD0 (ProcessImpacts, {} kinds) and Explosion vfunc 0xC7 (Update) for hits on the bike", kTypes);
	}

	void Listen()
	{
		static HitSink sink;
		static bool    done = false;
		if (done) {
			return;
		}
		if (const auto source = RE::TESHitEvent::GetEventSource()) {
			source->RegisterSink(&sink);
			done = true;
			REX::INFO("listening for hits on her, for the bike's share while riding");
		} else {
			REX::ERROR("hit event source unavailable: hits on her while riding do nothing to the bike");
		}
	}

	void Watch(const RE::ObjectRefHandle& a_bike, bool a_riding)
	{
		g_bike = a_riding ? 0 : Number(a_bike);
		g_riding = a_riding && a_bike;
	}

	std::vector<Hit> Take()
	{
		const std::scoped_lock lock{ g_lock };
		return std::exchange(g_hits, {});
	}
}
