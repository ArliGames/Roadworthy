#include "Salvage.h"

#include "Hooks.h"
#include "Platform.h"

#include <atomic>
#include <format>
#include <random>
#include <string>
#include <vector>

// How a wreck gets its prompt. Two records of the game's are the world's motorcycles, both the same model, and the game offers nothing for either:
//   - a movable thing (MSTT, 41 of them with the add-ons): the crosshair takes it, but it has no text, and activating things of its kind is refused before they are asked;
//   - scenery (STAT, 47 of them): merged with the scenery around it, so the crosshair's ray hits it and is told of no one thing. The game leaves such things out of its
//     cells' lists too, but each can be asked for by its number (Wrecks.inc) and knows where it lies.
// So three places are answered for, and only for those two:
//   - the crosshair's result, as it is stored: nothing taken, but the spot its ray hit is on a scenery one (Salvage.h On): then that one is it;
//   - what it offers (TESBoundObject's function 0x60): "Salvage", and "Empty" under it as at a container;
//   - the activate button, where it activates what the crosshair has: she gets the parts, as the game's plants do it in theirs.
// Nothing is placed in the world, no record of the game's is changed, and nothing is written on the wrecks.
namespace Salvage
{
	namespace
	{
		constexpr auto          kFile = "Roadworthy.esp";
		constexpr std::uint32_t kScenery = 0x0017935A, kMovable = 0x00188D4C;  // Fallout4.esm: Motorcycle01_Static and Motorcycle01, the same model
		constexpr auto          kName = "Wrecked Motorcycle", kVerb = "Salvage", kEmpty = "Empty";

		std::array<RE::TESBoundObject*, kParts> g_items{};
		std::atomic<const RE::TESForm*>         g_scenery{ nullptr }, g_movable{ nullptr };  // none until everything is there
		float (*g_days)(){ nullptr };
		bool  g_ready{ false };

		bool OfWreck(const RE::TESForm* a_base) { return a_base && (a_base == g_scenery || a_base == g_movable); }

		using TextFn = bool (*)(RE::TESBoundObject*, RE::TESObjectREFR*, RE::BSString&);
		using ActivateFn = bool (*)(RE::TESObjectREFR*, RE::TESObjectREFR*, RE::TESBoundObject*, std::int32_t, bool, bool, bool);

		// the crosshair's record (now 994570's first argument, in 1.10.163 9E4EB0's): what it has, and where its ray met something
		struct Crosshair
		{
			std::byte     other[0x50];
			RE::NiPoint3  hit;      // 50: as of its last look; as far as can be if there was nothing
			std::uint8_t  hasHit;   // 5C
		};
		static_assert(offsetof(Crosshair, hit) == 0x50 && offsetof(Crosshair, hasHit) == 0x5C);
		// what it is about to have, in both the first of several
		struct Result
		{
			RE::ObjectRefHandle what;
		};
		static_assert(sizeof(RE::ObjectRefHandle) == 4);
		using StoreFn = void (*)(Crosshair*, Result*, const float*);
		StoreFn    g_store{ nullptr };
		ActivateFn g_activate{ nullptr };

		struct InFile
		{
			const char*                file;
			std::vector<std::uint32_t> number;
		};
		std::vector<std::uint32_t> g_numbers;  // the scenery ones' form IDs in this game

		struct Wreck
		{
			RE::ObjectRefHandle ref;
			Spot                at, angle;
			float               scale;
		};
		// The scenery ones near the spot she looks at, asked for no more than once a second and only while she looks at something in reach. Her update does it, one
		// thread at a time.
		struct
		{
			std::vector<Wreck> list;
			RE::NiPoint3       around{};
			double             when{ -1.0 };
		} g_near;
		constexpr float kLookAround = 500.0f;

		Spot At(const RE::NiPoint3& a_p) { return { a_p.x, a_p.y, a_p.z }; }

		RE::ObjectRefHandle SceneryAt(const RE::NiPoint3& a_hit)
		{
			const double now = Platform::NowSeconds();
			if (now - g_near.when > 1.0 || a_hit.GetDistance(g_near.around) > kLookAround - kFar) {
				g_near.when = now;
				g_near.around = a_hit;
				g_near.list.clear();
				for (const auto number : g_numbers) {
					const auto form = RE::TESForm::GetFormByID(number);  // only there while its cell is
					const auto ref = form ? form->As<RE::TESObjectREFR>() : nullptr;
					const auto cell = ref ? ref->GetParentCell() : nullptr;
					if (cell && cell->IsAttached() && ref->GetObjectReference() == g_scenery.load() && !ref->IsDisabled() && !ref->IsDeleted() &&
						ref->GetPosition().GetDistance(a_hit) < kLookAround) {
						g_near.list.push_back({ ref->GetHandle(), At(ref->GetPosition()), At(ref->data.angle), static_cast<float>(ref->refScale) / 100.0f });
					}
				}
			}
			for (const auto& w : g_near.list) {
				if (On(At(a_hit), w.at, w.angle, w.scale)) {
					return w.ref;
				}
			}
			return {};
		}

		void StoreHook(Crosshair* a_crosshair, Result* a_result, const float* a_hit)
		{
			if (g_scenery.load() && !a_result->what && a_crosshair->hasHit) {
				const auto  hit = a_crosshair->hit;  // the last look's: one frame old
				const auto* player = RE::PlayerCharacter::GetSingleton();
				if (player && InReach(At(hit), At(player->GetPosition()))) {
					a_result->what = SceneryAt(hit);
				}
			}
			g_store(a_crosshair, a_result, a_hit);
		}

		bool Give(RE::TESObjectREFR* a_wreck)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto id = a_wreck->GetFormID();
			const auto day = g_days();
			if (!player || emptied.Is(id, day)) {
				return false;  // as the game has it for anything that can't be activated, with its sound for that
			}
			static std::mt19937 random{ std::random_device{}() };
			const auto          number = [] { return std::uniform_real_distribution<float>{ 0.0f, 1.0f }(random); };
			const float         howMany = number(), first = number(), second = number();
			const auto          found = Draw(howMany, first, second);
			std::string         what;
			for (std::size_t i = 0; i < found.count; ++i) {
				const auto item = g_items[found.part[i]];
				player->AddObjectToContainer(item, nullptr, 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);  // with the game's own "added" message
				what += std::format("{}{}", i ? " and " : "", kKinds[found.part[i]].name);
			}
			player->PlayPickUpSound(g_items[found.part[0]], true, false);
			const auto empty = emptied.Add(id, day);
			const auto at = a_wreck->GetPosition();
			REX::INFO("salvage: {} from the motorcycle {:08X} at ({:.0f}, {:.0f}, {:.0f}), day {:.2f}; {} of them empty now", what, id, at.x, at.y, at.z, day, empty);
			return true;
		}

		bool ActivateHook(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_who, RE::TESBoundObject* a_what, std::int32_t a_count, bool a_1, bool a_2, bool a_3)
		{
			return a_ref && OfWreck(a_ref->GetObjectReference()) ? Give(a_ref) : g_activate(a_ref, a_who, a_what, a_count, a_1, a_2, a_3);
		}

		// one for each of the two classes: what was in the table before
		template <int N>
		struct Of
		{
			static inline TextFn text{ nullptr };

			static bool TextHook(RE::TESBoundObject* a_this, RE::TESObjectREFR* a_ref, RE::BSString& a_text)
			{
				if (!a_ref || !OfWreck(a_this)) {
					return text(a_this, a_ref, a_text);
				}
				const auto mine = emptied.Is(a_ref->GetFormID(), g_days()) ? std::format("{}\n{}\n{}", kName, kVerb, kEmpty) : std::format("{}\n{}", kName, kVerb);
				a_text.Set(mine.c_str(), 0);
				return true;
			}

			static void Put(REL::ID a_table)
			{
				REL::Relocation<std::uintptr_t> vtbl{ a_table };
				text = reinterpret_cast<TextFn>(vtbl.write_vfunc(0x60, reinterpret_cast<std::uintptr_t>(&TextHook)));
			}
		};

		// one call of the game's put through us; another mod's in its place is kept and called
		template <class Fn>
		bool Take(const char* a_what, std::uintptr_t a_site, std::uintptr_t a_function, Fn a_mine, Fn& a_before)
		{
			auto&      tramp = REL::GetTrampoline();
			const auto other = Hooks::CallOfAnotherMod(a_site);
			if ((!Hooks::CallsTo(a_site, a_function) && !other) || tramp.free_size() < 14) {
				REX::ERROR("salvage: {} is changed by something else or there is no room ({} bytes)", a_what, tramp.free_size());
				return false;
			}
			if (other) {
				REX::INFO("salvage: {} is called by way of {} here, which is kept", a_what, Hooks::ModNameAt(other));
			}
			a_before = reinterpret_cast<Fn>(tramp.write_call<5>(a_site, reinterpret_cast<std::uintptr_t>(a_mine)));
			return true;
		}
	}

	void Register()
	{
		const auto  dh = RE::TESDataHandler::GetSingleton();
		std::string missing;
		for (std::size_t i = 0; i < kParts; ++i) {
			const auto form = dh ? dh->LookupForm(kKinds[i].item, kFile) : nullptr;
			g_items[i] = form ? form->As<RE::TESBoundObject>() : nullptr;
			if (!g_items[i]) {
				missing += std::format(" {} ({:03X})", kKinds[i].name, kKinds[i].item);
			}
		}
		const auto scenery = RE::TESForm::GetFormByID(kScenery), movable = RE::TESForm::GetFormByID(kMovable);
		if (!missing.empty() || !scenery || !movable || !g_ready) {
			REX::ERROR("salvage: no parts from the world's motorcycles;{}{}{}", missing.empty() ? "" : " not in Roadworthy.esp:" + missing, scenery && movable ? "" : " their records aren't the game's",
				g_ready ? "" : " their places in the game aren't ours");
			return;
		}
		const InFile wrecks[]{
#include "Wrecks.inc"
		};
		g_numbers.clear();
		for (const auto& w : wrecks) {
			for (const auto number : w.number) {
				if (const auto id = dh->LookupFormID(number, w.file)) {  // none: an add-on she doesn't have
					g_numbers.push_back(id);
				}
			}
		}
		g_movable = movable;
		g_scenery = scenery;
		REX::INFO("salvage: the world's motorcycles ({:08X}, {:08X}) give one or two of {} parts each, again after {:.0f} days; {} of them are scenery", kScenery, kMovable, static_cast<std::size_t>(kParts), kDaysEmpty, g_numbers.size());
	}

	void Install(float (*a_days)())
	{
		g_days = a_days;
		// the crosshair's result as it is stored; then the activate button's own activating (D69B80, in 1.10.163 EAD140)
		g_ready = Take("the crosshair's result", Hooks::Place(2219554, 0x225B, 0x19BC), REL::ID(2219550).address(), &StoreHook, g_store) &&
		          Take("the activate button", Hooks::Place(2233039, 0x31D, 0x38A), REL::ID(2201147).address(), &ActivateHook, g_activate);
		if (!g_ready) {
			return;
		}
		Of<0>::Put(RE::VTABLE::TESObjectSTAT[0]);
		Of<1>::Put(RE::VTABLE::BGSMovableStatic[0]);
		REX::INFO("salvage: the crosshair's result, the activate button and the two kinds' texts are ours (build 249); trampoline room left {} bytes", REL::GetTrampoline().free_size());
	}
}
