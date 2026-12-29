#include "Saddlebags.h"

#include "BagSpot.h"
#include "Drawing.h"
#include "Hooks.h"

#include "RE/B/BGSInventoryInterface.h"
#include "RE/C/ContainerMenu.h"
#include "RE/P/PlayerCamera.h"

namespace Saddlebags
{
	namespace
	{
		constexpr auto          kFile = "Roadworthy.esp";
		constexpr std::uint32_t kStorage = 0x836;  // the container's reference in our hidden cell

		// nullptr with an older Roadworthy.esp
		RE::TESObjectREFR* Storage()
		{
			static std::atomic<std::uint32_t> id{ 0 };  // its form ID in this game, once known
			if (const auto known = id.load()) {
				return RE::TESForm::GetFormByID<RE::TESObjectREFR>(known);
			}
			const auto dh = RE::TESDataHandler::GetSingleton();
			const auto ref = dh ? dh->LookupForm<RE::TESObjectREFR>(kStorage, kFile) : nullptr;
			if (ref) {
				id = ref->GetFormID();
			}
			return ref;
		}

		bool IsOurs(const RE::ObjectRefHandle& a_container)
		{
			const auto ref = a_container.get();
			return ref && ref.get() == Storage();
		}

		// ---- the weight limit
		// The container menu has four numbers (DisableHeavyItemsFunc): the weight in the container and what it holds, and the same for her. The game's
		// A534F0 fills them in when the menu opens and after each thing moved: a companion's own, "no limit" for everything else. From them it
		// marks what is too heavy (A561D0; the menu's movie makes nothing of it) and moves only as many as fit (103EE80 through A535C0). Both calls of A534F0 come here instead.
		using FillInFn = void (*)(RE::DisableHeavyItemsFunc*, const RE::ObjectRefHandle*);
		FillInFn g_originalFillIn{ nullptr };
		void     FillInHook(RE::DisableHeavyItemsFunc* a_weights, const RE::ObjectRefHandle* a_container)
		{
			const auto container = *a_container;
			g_originalFillIn(a_weights, a_container);
			if (IsOurs(container)) {
				a_weights->containerMaxEncumbrance = Holds();
				// never more than it holds: the game would take the space left, a number below 0, for a very large one
				a_weights->containerCurrEncumbrance = std::min(Storage()->GetWeightInContainer(), Holds());
			}
		}

		// Does at least one of these fit, by the game's own reckoning?
		bool OneFits(RE::ContainerMenu* a_menu, std::uint32_t a_index, std::uint32_t a_count)
		{
			const auto entry = a_menu->GetInventoryItemByListIndex(false, a_index);
			const auto items = RE::BGSInventoryInterface::GetSingleton();
			const auto item = entry && items && !entry->stackIndex.empty() ? items->RequestInventoryItem(entry->invHandle.id) : nullptr;
			if (!item) {
				return true;  // nothing to say about it: the game goes on as ever
			}
			using func_t = bool (*)(RE::DisableHeavyItemsFunc*, const RE::BGSInventoryItem*, std::uint32_t, std::uint32_t, std::uint32_t*, bool);
			static REL::Relocation<func_t> tooHeavy{ REL::ID(2222836) };  // A535C0; the last one: is it for her?
			std::uint32_t                  fit = a_count;
			tooHeavy(&a_menu->disableHeavyFunc, item, entry->stackIndex[0], a_count, &fit, false);
			return fit > 0;
		}

		// Something is moved from one side of the menu to the other. The game says "can't carry any more" only for companions; for any other container
		// it would go on to move none of them.
		using TransferFn = void (*)(RE::ContainerMenu*, std::uint32_t, std::uint32_t, bool);
		TransferFn g_originalTransfer{ nullptr };
		void       TransferHook(RE::ContainerMenu* a_menu, std::uint32_t a_index, std::uint32_t a_count, bool a_fromContainer)
		{
			if (!a_fromContainer && a_count && IsOurs(a_menu->containerRef) && !OneFits(a_menu, a_index, a_count)) {
				RE::SendHUDMessage::ShowHUDMessage("The saddlebags can't carry any more.", nullptr, true, false);
				REX::INFO("saddlebags: full, {:.1f} of {:.0f} weight", a_menu->disableHeavyFunc.containerCurrEncumbrance, Holds());
				return;
			}
			g_originalTransfer(a_menu, a_index, a_count, a_fromContainer);
		}

		// ---- build 185: their weight on the transfer screen
		// Her side of the screen has her weight at its foot, with an icon; the other side has nothing there. For the saddlebags the same is drawn on their
		// side: the bar, the icon and the numbers at the places they have on hers (Interface\ContainerMenu.swf), in the HUD's colour, which the game puts
		// on all of that side. The bags' list goes one line further down than hers, where the weight now stands, so it shows nine lines, as hers does.
		// All of it is the open menu's own and goes with it; no other container's screen is changed.
		using Curve = std::array<float, 4>;  // its control point and its end; it starts where the one before ends
		constexpr std::array<Curve, 19> kWeight{ {
			{ -2.95f, -15.0f, 0.0f, -15.0f }, { 2.95f, -15.0f, 5.05f, -12.9f }, { 7.1f, -10.85f, 7.1f, -7.85f }, { 6.8f, -5.75f, 6.8f, -5.75f }, { 8.7f, -5.75f, 8.7f, -5.75f }, { 10.0f, -5.5f, 10.95f, -4.5f },
			{ 11.95f, -3.5f, 12.2f, -2.25f }, { 15.05f, 11.05f, 15.05f, 11.05f }, { 15.3f, 12.6f, 14.35f, 13.8f }, { 13.35f, 15.0f, 11.7f, 15.0f }, { -11.75f, 15.0f, -11.75f, 15.0f }, { -13.4f, 15.0f, -14.35f, 13.8f },
			{ -15.35f, 12.6f, -15.05f, 11.05f }, { -12.2f, -2.25f, -12.2f, -2.25f }, { -12.0f, -3.5f, -11.0f, -4.5f }, { -10.0f, -5.5f, -8.75f, -5.75f }, { -6.8f, -5.75f, -6.8f, -5.75f }, { -7.15f, -6.75f, -7.15f, -7.85f },
			{ -7.15f, -10.85f, -5.05f, -12.9f },
		} };
		constexpr std::array<Curve, 8> kWeightHole{ {
			{ 4.25f, -9.7f, 3.0f, -11.0f }, { 1.8f, -12.2f, 0.0f, -12.2f }, { -1.75f, -12.2f, -3.0f, -11.0f }, { -4.25f, -9.7f, -4.25f, -7.95f }, { -4.25f, -6.15f, -3.0f, -4.9f }, { -1.75f, -3.7f, 0.0f, -3.7f },
			{ 1.8f, -3.7f, 3.0f, -4.9f }, { 4.25f, -6.15f, 4.25f, -7.95f },
		} };
		constexpr const char* kWeightText = "RoadworthyWeight";

		Drawing::Outline Outlined(std::span<const Curve> a_curves, double a_x, double a_y, double a_scale)
		{
			constexpr int    kSteps = 4;
			Drawing::Outline out;
			auto             from = a_curves.back();  // closed
			for (const auto& c : a_curves) {
				const bool straight = c[0] == c[2] && c[1] == c[3];
				for (int i = straight ? kSteps : 1; i <= kSteps; ++i) {
					const double t = static_cast<double>(i) / kSteps, u = 1.0 - t;
					out.push_back({ a_x + a_scale * (u * u * from[2] + 2.0 * u * t * c[0] + t * t * c[2]), a_y + a_scale * (u * u * from[3] + 2.0 * u * t * c[1] + t * t * c[3]) });
				}
				from = c;
			}
			return out;
		}

		// makes room and draws bar, icon and an empty text; false: the screen isn't as the game's own is (another mod's), nothing is changed
		bool MakeRoom(RE::ContainerMenu* a_menu, Drawing::Value& a_side, Drawing::Value& a_text)
		{
			using namespace Drawing;
			auto& menu = a_menu->menuObj;
			Value list, border, down, hers, herWeight;
			if (!menu.GetMember("ContainerList_mc", &list) || !list.IsObject() || !list.GetMember("border", &border) || !border.IsObject() || !list.GetMember("ScrollDown", &down) || !down.IsObject() ||
				!menu.GetMember("PlayerInventory_mc", &hers) || !hers.IsObject() || !hers.GetMember("PlayerWeight_tf", &herWeight) || !herWeight.IsObject()) {
				return false;
			}
			const double lines = Number(list, "numListItems"), height = Number(border, "height"), x = Number(herWeight, "x"), y = Number(herWeight, "y");
			REX::INFO("saddlebags: the transfer screen: {:.0f} lines, {:.1f} high; her weight at {:.1f}, {:.1f}", lines, height, x, y);
			if (lines != 10.0 || std::abs(height - 295.0) > 5.0 || std::abs(x - 43.0) > 3.0 || std::abs(y - 315.8) > 5.0) {
				return false;
			}
			list.SetMember("numListItems", Value(9.0));
			border.SetMember("height", Value(280.0));  // as high as hers
			down.SetMember("y", Value(Number(down, "y") - 27.5));
			const std::array<Value, 1> tenth{ Value(9.0) };
			if (Value clip; list.Invoke("GetClipByIndex", &clip, tenth) && clip.IsObject()) {
				clip.SetMember("visible", Value(false));  // the list doesn't look after it any more
			}
			auto& movie = *a_menu->uiMovie;
			Value bar, icon;
			bool  ok = AddShape(movie, a_side, bar, kWhite, { Box(6.2, 313.8, 152.0, 29.6) });
			bar.SetMember("alpha", Value(0.1));
			ok = AddShape(movie, a_side, icon, kWhite, { Outlined(kWeight, 25.0, 329.2, 0.63), Outlined(kWeightHole, 25.0, 329.2, 0.63) }) && ok;
			ok = AddText(movie, a_side, a_text, kBold, 20.7, 43.2, 336.1, 110.0, "") && ok;
			a_text.SetMember("name", Value(kWeightText));
			REX::INFO("saddlebags: their weight is on the screen, {}", ok ? "all drawn" : "with problems");
			return ok;
		}

		// The game writes the weight and the caps of one side (A56470): as the menu opens, before it fills in the lists for the first time, and after each
		// thing moved. On whichever thread the menu runs, as the menu's own functions.
		using WriteWeightFn = void (*)(RE::ContainerMenu*, bool, std::int32_t);
		WriteWeightFn g_originalWriteWeight{ nullptr };
		void          WriteWeightHook(RE::ContainerMenu* a_menu, bool a_container, std::int32_t a_caps)
		{
			g_originalWriteWeight(a_menu, a_container, a_caps);
			if (!a_container || !a_menu->uiMovie || !IsOurs(a_menu->containerRef)) {
				return;
			}
			Drawing::Value side, text;
			if (!a_menu->menuObj.GetMember("ContainerInventory_mc", &side) || !side.IsObject()) {
				return;
			}
			static std::atomic<bool> notTheGames{ false };  // for this session: another mod's screen, left as it is
			if (!Drawing::Child(side, kWeightText, text)) {
				if (notTheGames) {
					return;
				}
				if (!MakeRoom(a_menu, side, text)) {
					notTheGames = true;
					REX::WARN("saddlebags: the transfer screen isn't the game's own; their weight isn't shown on it");
					return;
				}
			}
			static std::string shown;
			shown = OfAll(Shown(Storage()->GetWeightInContainer()));
			text.SetMember("text", Drawing::Value(shown.c_str()));
		}

		// ---- build 185: their sounds, the game's own of its duffle bags (DRScDufflebagOpen and Close), from where the bike is
		RE::ObjectRefHandle g_heardAt;           // the bike they were opened at
		std::atomic<bool>   g_isOpen{ false };

		void Play(std::uint32_t a_sound)
		{
			const auto        sound = RE::TESForm::GetFormByID<RE::BGSSoundDescriptorForm>(a_sound);
			const auto        audio = RE::BSAudioManager::GetSingleton();
			const auto        bike = g_heardAt.get();
			const auto        model = bike ? bike->Get3D() : nullptr;
			RE::BSSoundHandle h;
			if (!sound || !audio || !model || !audio->GetSoundHandle(h, static_cast<RE::BSISoundDescriptor*>(sound), 0.0f, 0x10)) {
				REX::INFO("saddlebags: sound {:08X} not played ({})", a_sound, !sound ? "not found" : !model ? "no bike there" : "the game gave none");
				return;
			}
			h.SetObjectToFollow(model);
			h.Play();
		}

		class CloseSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event.opening && a_event.menuName == RE::ContainerMenu::MENU_NAME && g_isOpen.exchange(false)) {
					Play(0x0003C603);
					Tell("closed");
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Install()
	{
		const std::uintptr_t fillIn = REL::ID(2222835).address();  // A534F0
		// As the menu opens (A55B50) and after each thing moved (A54560). Build 184b: each one byte earlier, build 184 looked behind the E8 and so
		// had no limit (tools\re\check_calls.py looks them up in the game's file)
		const std::array sites{ Hooks::Place(2222851, 0x25, 0x25), Hooks::Place(2222840, 0x116, 0x127) };
		auto&            tramp = REL::GetTrampoline();
		if (!std::ranges::all_of(sites, [&](std::uintptr_t a_site) { return Hooks::CallsTo(a_site, fillIn); }) || tramp.free_size() < 32) {
			REX::ERROR("saddlebags: no weight limit, the game's code for it is changed by something else or there is no room ({} bytes)", tramp.free_size());
			return;
		}
		for (const auto site : sites) {
			g_originalFillIn = reinterpret_cast<FillInFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&FillInHook)));
		}
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::ContainerMenu[0] };
		g_originalTransfer = reinterpret_cast<TransferFn>(vtbl.write_vfunc(0x15, reinterpret_cast<std::uintptr_t>(&TransferHook)));
		g_originalWriteWeight = reinterpret_cast<WriteWeightFn>(vtbl.write_vfunc(0x1E, reinterpret_cast<std::uintptr_t>(&WriteWeightHook)));  // build 185
		REX::INFO("saddlebags: they hold {:.0f}, by the game's own weight limit for companions; trampoline room left {} bytes", Holds(), tramp.free_size());
	}

	bool LookedAt(RE::TESObjectREFR* a_bike)
	{
		const auto cam = RE::PlayerCamera::GetSingleton();
		const auto root = cam ? cam->cameraRoot.get() : nullptr;
		const auto model = a_bike ? a_bike->Get3D() : nullptr;
		if (!root || !model) {
			return false;
		}
		const auto& bike = model->world;
		// a direction in the world as the bike has it (the rows of the game's matrices are the thing's own x, y and z)
		const auto inBike = [&](float x, float y, float z) {
			BagSpot::Vec v;
			for (std::size_t k = 0; k < 3; ++k) {
				v[k] = bike.rotate[k].x * x + bike.rotate[k].y * y + bike.rotate[k].z * z;
			}
			return v;
		};
		const auto from = root->world.translate - bike.translate;
		const auto& way = root->world.rotate[1];  // the camera looks along its y
		return BagSpot::LookedAt(inBike(from.x, from.y, from.z), inBike(way.x, way.y, way.z)) && Storage();
	}

	void Listen()
	{
		static CloseSink sink;
		static bool      done = false;
		if (const auto ui = RE::UI::GetSingleton(); ui && !std::exchange(done, true)) {
			ui->RegisterSink<RE::MenuOpenCloseEvent>(&sink);
		}
	}

	void Open(RE::TESObjectREFR* a_bike)
	{
		const auto storage = Storage();
		if (!storage) {
			return;
		}
		Tell("opened");
		// what activating a container does (103E540): 0 = looking into it, false = no lid that opens first
		using func_t = void (*)(RE::TESObjectREFR*, std::int32_t, bool);
		static REL::Relocation<func_t> open{ REL::ID(2248608) };
		open(storage, 0, false);
		g_heardAt = a_bike ? a_bike->GetHandle() : RE::ObjectRefHandle();
		g_isOpen = true;
		Play(0x0003C602);
	}

	Held Look()
	{
		Held       held;
		const auto storage = Storage();
		if (!storage) {
			return held;
		}
		if (const auto list = storage->inventoryList) {
			const RE::BSAutoReadLock lock{ list->rwLock };
			held.kinds = list->data.size();
			for (const auto& item : list->data) {
				held.things += item.GetCount();
			}
		}
		held.weight = storage->GetWeightInContainer();
		return held;
	}

	void Tell(const char* a_when)
	{
		const auto storage = Storage();
		if (!storage) {
			REX::WARN("saddlebags: {}: no storage in {} (an older one?)", a_when, kFile);
			return;
		}
		const auto held = Look();
		REX::INFO("saddlebags: {}: {} things of {} kinds, {:.1f} of {:.0f} weight ({:08X})", a_when, held.things, held.kinds, held.weight, Holds(), storage->GetFormID());
	}
}
