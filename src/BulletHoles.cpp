#include "BulletHoles.h"

#include "BikeShape.h"

#include <cstddef>
#include <cstdint>

namespace BulletHoles
{
	namespace
	{
		// The game's own, as far as they are needed (330130, ID 2193660, drops an area's holes; 32EE30, ID 2193650, adds one).
		struct Hole  // BSDeferredDecal::BSDFDecal
		{
			std::byte             pad00[0x60];
			const RE::NiAVObject* on;  // 60, what it is fixed to
			std::byte             pad68[0xA0 - 0x68];
			float                 at[3];  // A0, seen from there
		};
		static_assert(offsetof(Hole, on) == 0x60 && offsetof(Hole, at) == 0xA0);
		struct Entry  // BSTempEffectScreenSpaceDecal
		{
			std::uintptr_t type;  // 00
			std::byte      pad08[0x38 - 0x08];
			const Hole*    hole;  // 38
		};
		static_assert(offsetof(Entry, hole) == 0x38);
		struct List  // BSTArray<NiPointer<BSTempEffect>>
		{
			Entry**       data;      // 00
			std::uint32_t capacity;  // 08
			std::uint32_t pad0C;
			std::uint32_t size;  // 10
		};
		static_assert(offsetof(List, size) == 0x10);
		constexpr std::size_t kListAt = 0x21B8;  // in BGSDecalManager
	}

	void Remove(const RE::NiAVObject* a_bike, std::uint32_t a_parts)
	{
		static REL::Relocation<std::byte**>                  manager{ REL::ID(4796551) };
		static REL::Relocation<REX::W32::CRITICAL_SECTION*>  adding{ REL::ID(4796548) };  // the game holds it while it adds a hole
		static REL::Relocation<std::uintptr_t>               type{ RE::VTABLE::__BSTempEffectScreenSpaceDecal[0] };
		static REL::Relocation<void* (*)(List*, Entry***, Entry***)> erase{ REL::ID(2193773) };  // takes one off; its last owner gone, it leaves the picture too
		if (!a_bike || !*manager) {
			return;
		}
		if (a_parts & (1u << BikeLook::kPanels)) {
			a_parts |= 1u << BikeLook::kTrim;  // it sits on the panels and is never repaired by itself
		}
		int bikes = 0, gone = 0;
		REX::W32::EnterCriticalSection(adding.get());
		auto& list = *reinterpret_cast<List*>(*manager + kListAt);
		for (std::uint32_t i = list.size; i-- > 0;) {  // from the end: taking one off moves up those behind it
			const auto entry = list.data[i];
			if (!entry || entry->type != type.address() || !entry->hole || entry->hole->on != a_bike) {
				continue;
			}
			++bikes;
			const auto& at = entry->hole->at;
			if (a_parts ? (BikeShape::Under({ at[0], at[1], at[2] }) & a_parts) != 0 : BikeShape::OnMissingFender({ at[0], at[1], at[2] })) {
				Entry **it = list.data + i, **next = nullptr;
				erase(&list, &next, &it);
				++gone;
			}
		}
		const auto left = list.size;
		REX::W32::LeaveCriticalSection(adding.get());
		REX::INFO("bullet holes: {} of the bike's {} removed (parts {:02X}), {} left in the world", gone, bikes, a_parts, left);
	}
}
