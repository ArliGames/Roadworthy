#include "Quest.h"

#include "Holotape.h"
#include "Platform.h"
#include "QuestSteps.h"

#include <atomic>

namespace Quest
{
	namespace
	{
		using QuestSteps::Step;

		constexpr auto kFile = "Roadworthy.esp";

		// in there
		enum Form : std::uint32_t
		{
			kRideable = 0x801,  // ACTI, the motorcycle she rides
			kTapeMenu = 0x80F,  // TERM
			kTape = 0x810,      // NOTE
			kOldBike = 0x811,   // ACTI, the old motorcycle; kTheOldBike is the one that stands by the cave
			kSmall = 0x812,     // QUST, "Read the mechanic's holotape"
			kBail = 0x813,      // QUST, "Out on Bail"
			kTheTape = 0x815,   // REFR, from here on
			kTheOldBike = 0x816,
			kCablesMarker = 0x817,
			kKeysMarker = 0x818,
			kKitMarker = 0x819,
			kCables = 0x81A,  // MISC
			kKeys = 0x81B,    // KEYM
			kKit = 0x81C,     // MISC
			kTheCables = 0x81D,  // REFR, the parts themselves
			kTheKeys = 0x81E,
			kTheKit = 0x81F
		};

		// Where everything goes (the tape: tools\quest\tape_spot.py, in the open front of the garage's red workbench since build 126, which can't be scrapped as the
		// yellow machine can; the old motorcycle: place.py, from its mesh and the land). Interiors by their cell, the rest in the
		// Commonwealth. The markers are in the middle of what they point at: the toolbox at the end of the Mole Rat Den, the wall locker in the BADTFL
		// jail room, the crate at the back of the Wicked Shipping trailer.
		// Each is put out once, when it's still where it waits: a save that has the quest already gets what a newer build adds (build 125).
		// The angles count since build 131. Up to 130 nothing outdoors was turned (PutOut); the tape and the kit lie as Arli has seen them since.
		// Build 159: what moved things from the spots of builds 122 to 130, and turned the old motorcycle of those, is out: only test saves had them.
		struct Place
		{
			Form          thing;
			RE::NiPoint3  waits;     // in the hidden cell (make_esp.py; check_esp.py compares them)
			std::uint32_t interior;  // 0 = the Commonwealth
			RE::NiPoint3  pos, angle;
			const char*   what;
			bool          withBail{ false };  // only once "Out on Bail" runs (build 127)
		};
		constexpr std::uint32_t kCommonwealth = 0x3C;
		constexpr Place         kPlaces[]{
			{ kTheTape, { 0.0f, 0.0f, 64.0f }, 0, { -70365.4f, 79536.4f, 7416.5f }, {}, "the tape on the workbench" },
			{ kCablesMarker, { 0.0f, 512.0f, 64.0f }, 0x0005E62F, { 1732.0f, -2785.0f, -285.0f }, {}, "the marker at the cave's toolbox" },
			{ kKeysMarker, { 128.0f, 512.0f, 64.0f }, 0x00026840, { 1296.0f, 2208.0f, -294.0f }, {}, "the marker at the jail room's wall locker" },
			{ kKitMarker, { 256.0f, 512.0f, 64.0f }, 0, { -83519.0f, 64673.0f, 7286.0f }, {}, "the marker at the trailer's crate" },
			{ kTheKit, { 256.0f, -512.0f, 64.0f }, 0, { -83519.2f, 64672.5f, 7277.8f }, {}, "the fusion conversion kit on the trailer's crate", true },
			{ kTheOldBike, { 512.0f, 0.0f, 64.0f }, 0, { -70148.0f, 77188.0f, 7055.8f }, { -0.0086f, -0.0610f, 4.8523f }, "the old motorcycle by the cave" }  // last: while it waits, the save doesn't have the quest
		};

		// The three parts (build 127): the quest holds each by an entry (alias) that makes it a quest item, which she can't drop. container: the toolbox or the locker it
		// goes into, the game's own; those are in memory only near her, so it goes in when she comes into the cave or the station, before she can look into them. The
		// game keeps it in there when it empties and refills the container (34F8C0 keeps what a quest holds).
		struct Part
		{
			Form          thing, item;
			std::uint32_t entry, objective, container;  // container 0: it lies in the open, kPlaces has it
			const char*   what;
		};
		constexpr Part kParts[]{
			{ kTheCables, kCables, 3, 10, 0x0008CC31, "the throttle cables" },
			{ kTheKeys, kKeys, 4, 20, 0x001AD2B1, "Opie's keys" },
			{ kTheKit, kKit, 5, 30, 0, "the fusion conversion kit" }
		};

		constexpr std::uint8_t  kShown = 1, kCompleted = 3;  // an objective's state, as Papyrus SetObjectiveDisplayed and SetObjectiveCompleted set it
		constexpr std::uint16_t kSmallDone = 20;             // the small quest's stage that completes it
		constexpr std::uint16_t kBailBegins = 10;            // the other's stage with its text in the Pip-Boy
		constexpr std::uint16_t kBailDone = 100;             // and the one that completes it (build 129)
		constexpr std::uint32_t kRepairIt = 40, kFuelIt = 50;  // its objectives after the parts
		constexpr std::uint32_t kOldBikeEntry = 6;             // and its entry for the old motorcycle, for the marker
		constexpr std::uint32_t kOldBikeBit = 1u << std::size(kParts);  // in triedToHold, after the parts

		std::atomic<bool> readTape{ false };  // the interface's thread tells
		std::atomic<bool> busy{ false };      // a step is waiting for its turn as an F4SE task
		std::atomic<int>  game{ 0 };          // counts the games loaded and started: a step asked for in one isn't done in the next
		struct
		{
			std::uint32_t tried{ 0 };  // which of kPlaces were put out since the save was loaded: each once, if it didn't work the log says so
			std::uint32_t triedToHold{ 0 }, triedToPutIn{ 0 };  // which of kParts, the same
			double        startedAt{ -100.0 };  // a quest starts a little after it's asked to
			bool          toldNotOffered{ false };
			bool          triedToTakeAway{ false };  // the old motorcycle
			bool          lookedForLeft{ false };    // whether a part is left with her after the repair
		} now;
		using QuestSteps::Prompt;
		std::atomic<Prompt> prompt{ Prompt::kNone };  // what the old motorcycle offers her
		constexpr std::uint32_t kLocksmith = 0x000523FF;  // the game's perk, its first rank: hotwiring takes it (build 161, Arli)
		std::string             hotwire, needsPerk;       // "Hotwire (Locksmith 1)" and the message without it, the perk's name as the game has it; made once, before any game is loaded

		template <class T>
		T* Find(std::uint32_t a_form)
		{
			const auto dh = RE::TESDataHandler::GetSingleton();
			if constexpr (T::FORM_ID == RE::ENUM_FORM_ID::kNONE) {
				const auto form = dh ? dh->LookupForm(a_form, kFile) : nullptr;  // a general kind, as any item: LookupForm<T> compares the exact kind and never finds one (build 127)
				return form ? form->As<T>() : nullptr;
			} else {
				return dh ? dh->LookupForm<T>(a_form, kFile) : nullptr;
			}
		}

		// ---- what the game's own Papyrus functions for quests call (Ghidra, 2026-12-18)

		// Quest.Start: asks the story manager, which starts it a moment later
		bool Start(RE::TESQuest* a_quest)
		{
			using func_t = bool (*)(RE::TESQuest*, bool*, bool);
			static REL::Relocation<func_t> func{ REL::ID(2207742) };  // 66B440
			bool                           later = false;
			return func(a_quest, &later, false);
		}

		RE::BGSQuestObjective* Objective(RE::TESQuest* a_quest, std::uint32_t a_number)
		{
			using func_t = RE::BGSQuestObjective* (*)(RE::TESQuest*, std::uint32_t);
			static REL::Relocation<func_t> func{ REL::ID(2207719) };  // 66A290
			return func(a_quest, a_number);
		}

		// with the message on the screen; the first one shown also starts the quest there (its title and animation) and has the game track it, if it tracks none
		void SetObjective(RE::TESQuest* a_quest, std::uint32_t a_number, std::uint8_t a_state)
		{
			using func_t = void (*)(RE::BGSQuestObjective*, std::int32_t);
			static REL::Relocation<func_t> func{ REL::ID(2206662) };  // 629BC0
			if (const auto objective = Objective(a_quest, a_number)) {
				func(objective, a_state);
			} else {
				REX::ERROR("quest {:08X}: it has no objective {}", a_quest->GetFormID(), a_number);
			}
		}

		// Quest.SetActive: shows its markers, next to those of any other quest being tracked
		void Track(RE::TESQuest* a_quest)
		{
			using func_t = void (*)(RE::TESQuest*, bool);
			static REL::Relocation<func_t> func{ REL::ID(2207734) };  // 66AE00
			func(a_quest, true);
		}

		// the game's MoveTo, as Driver.cpp has it (build 20): moves a thing anywhere, its area loaded or not
		void MoveRefrToPosition(RE::TESObjectREFR* a_ref, RE::TESObjectCELL* a_cell, RE::TESWorldSpace* a_world, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_angle)
		{
			using func_t = void (*)(RE::TESObjectREFR*, std::uint32_t*, RE::TESObjectCELL*, RE::TESWorldSpace*, const RE::NiPoint3*, const RE::NiPoint3*);
			static REL::Relocation<func_t> func{ REL::ID(2254251) };
			std::uint32_t                  noHandle = 0;
			func(a_ref, &noHandle, a_cell, a_world, &a_pos, &a_angle);
		}

		// ReferenceAlias.ForceRefTo: a thing into one of a running quest's entries
		void Hold(RE::TESQuest* a_quest, std::uint32_t a_entry, RE::TESObjectREFR* a_ref)
		{
			using func_t = void (*)(RE::TESQuest*, std::uint32_t, RE::TESObjectREFR*);
			static REL::Relocation<func_t> func{ REL::ID(2207791) };  // 66FEB0
			func(a_quest, a_entry, a_ref);
		}

		// ObjectReference.AddItem with a placed thing (not a copy of it), as the game's bobblehead stand does: what the quest holds stays held
		void PutInto(RE::TESObjectREFR* a_container, RE::TESObjectREFR* a_ref)
		{
			using func_t = void (*)(RE::TESObjectREFR*, RE::TESObjectREFR*, bool, std::uint32_t, RE::BSScript::IVirtualMachine*);
			static REL::Relocation<func_t> func{ REL::ID(2253997) };  // 1173DF0; the last two are for its own error lines in the Papyrus log
			const auto                     scripts = RE::GameVM::GetSingleton();
			func(a_container, a_ref, true, 0, scripts ? scripts->GetVM().get() : nullptr);
		}

		// what a thing is inside of, if anything (its container or whoever carries it)
		RE::NiPointer<RE::TESObjectREFR> Holder(const RE::TESObjectREFR* a_ref)
		{
			using func_t = RE::ObjectRefHandle* (*)(RE::ExtraDataList*, RE::ObjectRefHandle*);
			static REL::Relocation<func_t> func{ REL::ID(2190241) };  // 2803F0
			RE::ObjectRefHandle            handle;
			return a_ref->extraList ? func(a_ref->extraList.get(), &handle)->get() : nullptr;
		}

		// ObjectReference.RemoveItem with a placed thing: that very one is taken out of whoever has it and is gone, with the game's "removed" message
		void TakeFrom(RE::TESObjectREFR* a_holder, RE::TESObjectREFR* a_ref)
		{
			using func_t = void (*)(RE::TESObjectREFR*, RE::TESObjectREFR*, std::uint16_t, bool, RE::TESObjectREFR*, std::uint32_t, RE::BSScript::IVirtualMachine*);
			static REL::Relocation<func_t> func{ REL::ID(2254289) };  // 1183270; the third is for a number of its own, which the placed thing is instead
			const auto                     scripts = RE::GameVM::GetSingleton();
			func(a_holder, a_ref, 0, false, nullptr, 0, scripts ? scripts->GetVM().get() : nullptr);
		}

		// Build 130: a save doesn't keep which placed thing lies in a container that isn't persistent, as the toolbox and the locker are, so after loading one made
		// while a part lay in there, it's only a thing of its kind for the game, still held by the quest (TEST.md build 129 Test 1: Opie's keys). The kinds are ours alone.
		void TakeKind(RE::TESObjectREFR* a_holder, std::uint32_t a_item, std::uint32_t a_count)
		{
			const RE::PlayerCharacter::ScopedInventoryChangeMessageContext told(false, false);
			RE::TESObjectREFR::RemoveItemData                              rd(Find<RE::TESBoundObject>(a_item), static_cast<std::int32_t>(a_count));
			a_holder->RemoveItem(rd);
		}

		// Quest.Stop: the quest lets go of all it holds; completed, it stays so in the Pip-Boy
		void Stop(RE::TESQuest* a_quest)
		{
			using func_t = void (*)(RE::TESQuest*, bool);
			static REL::Relocation<func_t> func{ REL::ID(2207727) };  // 66A910
			func(a_quest, false);
		}

		std::uint32_t Count(RE::TESObjectREFR* a_holder, std::uint32_t a_item)
		{
			const auto item = Find<RE::TESBoundObject>(a_item);
			return item ? a_holder->GetInventoryObjectCount(item) : 0;
		}

		// a part's toolbox or locker, when she is in the same place with it
		RE::TESObjectREFR* ContainerHere(const Part& a_part)
		{
			const auto container = a_part.container ? RE::TESForm::GetFormByID<RE::TESObjectREFR>(a_part.container) : nullptr;
			const auto cell = container ? container->GetParentCell() : nullptr;
			return cell && cell->IsAttached() && !container->IsDeleted() && !container->IsDisabled() ? container : nullptr;
		}

		QuestSteps::Quest Look(RE::TESQuest* a_quest)
		{
			QuestSteps::Quest q;
			const auto        objective = Objective(a_quest, 10);
			q.done = (a_quest->data.flags & 2) != 0;
			q.started = (a_quest->data.flags & 1) != 0 || a_quest->alreadyRun || q.done;
			q.ready = (a_quest->data.flags & 1) != 0 && !a_quest->promoteTask.get();
			q.shown = objective && objective->state != 0;
			return q;
		}

		std::string Where(const RE::TESObjectREFR* a_ref)
		{
			const auto cell = a_ref->GetParentCell();
			const auto& p = a_ref->data.location;
			return std::format("({:.1f}, {:.1f}, {:.1f}), {}", p.x, p.y, p.z, cell ? std::format("cell {:08X}{}", cell->GetFormID(), cell->IsAttached() ? ", loaded" : "") : "area not loaded");
		}

		bool Near(const RE::NiPoint3& a_one, const RE::NiPoint3& a_other, float a_within)
		{
			return std::fabs(a_one.x - a_other.x) < a_within && std::fabs(a_one.y - a_other.y) < a_within && std::fabs(a_one.z - a_other.z) < a_within;
		}

		bool Waits(const RE::TESObjectREFR* a_ref, const Place& a_place) { return Near(a_ref->data.location, a_place.waits, 1.0f); }

		QuestSteps::Part LookAt(std::uint32_t a_index, RE::TESObjectREFR* a_player, RE::TESQuest* a_bail)
		{
			const auto&      part = kParts[a_index];
			const auto       bit = 1u << a_index;
			QuestSteps::Part p;
			p.toHold = !(now.triedToHold & bit) && !a_bail->GetAliasedRef(part.entry).get();
			p.withHer = Count(a_player, part.item) > 0;
			const auto objective = Objective(a_bail, part.objective);
			p.found = objective && objective->state == kCompleted;
			if (!(now.triedToPutIn & bit) && !p.withHer && !p.found) {
				const auto container = ContainerHere(part);
				const auto thing = container ? Find<RE::TESObjectREFR>(part.thing) : nullptr;
				p.toPutIn = thing && Count(container, part.item) == 0 && !Holder(thing);
			}
			return p;
		}

		std::uint8_t StateOf(RE::TESQuest* a_quest, std::uint32_t a_objective)
		{
			const auto objective = Objective(a_quest, a_objective);
			return objective ? static_cast<std::uint8_t>(objective->state) : std::uint8_t{ 0 };
		}

		// Build 129: the crosshair only takes things whose record has a name (513830). The old motorcycle's has none in the plugin file, and gets the rideable one's
		// once she can repair it, so that's when its "Repair" is there. Only in the game's memory: our own record, and nothing of it goes into a save.
		// Build 161: or once she can hotwire it; what it says then comes from PromptTextHook.
		void Offer(Prompt a_prompt)
		{
			const auto old = Find<RE::TESObjectACTI>(kOldBike);
			const auto rideable = Find<RE::TESObjectACTI>(kRideable);
			const bool named = a_prompt != Prompt::kNone;
			bool       other = prompt.exchange(a_prompt) != a_prompt && named;
			if (old && rideable && old->fullName.empty() == named) {
				old->fullName = named ? rideable->fullName : RE::BGSLocalizedString{};
				other = true;
			}
			if (other) {
				REX::INFO("quest: the old motorcycle's prompt {}", a_prompt == Prompt::kRepair ? "is there, \"Repair\": she has all three parts" :
					named ? std::format("is there, \"{}\": she has the cables and the kit, not the keys; the perk: {}", hotwire, a_prompt == Prompt::kHotwire ? "yes" : "no") : "is gone");
			}
		}

		// Build 161: what a thing in the crosshair is called and offers, "name\nverb" (TESObjectREFR 5138C0 asks its record's virtual function 0x60; an activator's is
		// 45B810). The verb of our old motorcycle is "Repair" in the plugin file; when she can only hotwire it, this says so instead. The game keeps the verbs of all
		// activators in one table, which isn't ours to change while it is read, so it's the answer that is changed, for this one record. The same with and without the perk.
		using PromptTextFn = bool (*)(RE::TESObjectACTI*, RE::TESObjectREFR*, RE::BSString&);
		PromptTextFn g_promptText{ nullptr };
		bool         PromptTextHook(RE::TESObjectACTI* a_this, RE::TESObjectREFR* a_ref, RE::BSString& a_text)
		{
			const bool there = g_promptText(a_this, a_ref, a_text);
			const auto offered = prompt.load();
			if (there && (offered == Prompt::kHotwire || offered == Prompt::kNeedsPerk) && a_this == Find<RE::TESObjectACTI>(kOldBike)) {
				const std::string_view text{ a_text.c_str() ? a_text.c_str() : "" };
				const auto             mine = std::format("{}\n{}", text.substr(0, text.find('\n')), hotwire);
				a_text.Set(mine.c_str(), 0);
			}
			return there;
		}

		// which of kPlaces are to be put out, one bit each
		std::uint32_t ToPlace(bool a_bailRuns)
		{
			std::uint32_t which = 0;
			for (std::uint32_t i = 0; i < std::size(kPlaces); ++i) {
				const auto& place = kPlaces[i];
				const auto  ref = place.withBail && !a_bailRuns ? nullptr : Find<RE::TESObjectREFR>(place.thing);
				if (ref && !ref->IsDeleted() && Waits(ref, place)) {  // deleted: the kit, used up in the repair
					which |= 1u << i;
				}
			}
			return which;
		}

		void PutOut(std::uint32_t a_which)
		{
			const auto world = RE::TESForm::GetFormByID<RE::TESWorldSpace>(kCommonwealth);
			for (std::uint32_t i = 0; i < std::size(kPlaces); ++i) {
				if (!(a_which & (1u << i))) {
					continue;
				}
				const auto& place = kPlaces[i];
				const auto ref = Find<RE::TESObjectREFR>(place.thing);
				const auto cell = place.interior ? RE::TESForm::GetFormByID<RE::TESObjectCELL>(place.interior) : nullptr;
				if (!ref || (place.interior ? !cell : !world)) {
					REX::ERROR("quest: {} can't be put out ({})", place.what, ref ? "its place isn't known to the game" : "it isn't there");
					continue;
				}
				const RE::NiPointer<RE::TESObjectREFR> held{ ref };  // alive through the move
				// Build 131: the game's move (1181020) sets the angle only if it's given a cell and that is loaded. So the angle first, which also goes into the
				// save; the model is made from it when the area loads.
				ref->SetAngleOnReference(place.angle);
				MoveRefrToPosition(ref, cell, place.interior ? nullptr : world, place.pos, place.angle);
				const auto& angle = ref->data.angle;
				REX::INFO("quest: {} put out ({:08X}), now at {}, angle ({:.3f}, {:.3f}, {:.3f})", place.what, ref->GetFormID(), Where(ref), angle.x, angle.y, angle.z);
			}
		}

		void HoldParts(RE::TESQuest* a_bail, std::uint32_t a_which)
		{
			for (std::uint32_t i = 0; i < std::size(kParts); ++i) {
				const auto& part = kParts[i];
				const auto  thing = Find<RE::TESObjectREFR>(part.thing);
				if (!(a_which & (1u << i)) || !thing) {
					continue;
				}
				if (a_bail->aliasedHandles.size() != a_bail->aliases.size()) {
					REX::ERROR("quest: {} can't be held, the quest has room for {} things and {} entries", part.what, a_bail->aliasedHandles.size(), a_bail->aliases.size());
					continue;
				}
				Hold(a_bail, part.entry, thing);
				REX::INFO("quest: {} ({:08X}) given to the running quest, which began without it; held: {}", part.what, thing->GetFormID(), a_bail->GetAliasedRef(part.entry).get().get() == thing);
			}
			if (const auto oldBike = a_which & kOldBikeBit ? Find<RE::TESObjectREFR>(kTheOldBike) : nullptr) {
				if (a_bail->aliasedHandles.size() != a_bail->aliases.size()) {
					REX::ERROR("quest: the old motorcycle can't be held, the quest has room for {} things and {} entries", a_bail->aliasedHandles.size(), a_bail->aliases.size());
					return;
				}
				Hold(a_bail, kOldBikeEntry, oldBike);
				REX::INFO("quest: the old motorcycle ({:08X}) given to the running quest for its marker; held: {}", oldBike->GetFormID(), a_bail->GetAliasedRef(kOldBikeEntry).get().get() == oldBike);
			}
		}

		void PutIn(std::uint32_t a_which)
		{
			for (std::uint32_t i = 0; i < std::size(kParts); ++i) {
				const auto& part = kParts[i];
				const auto  container = a_which & (1u << i) ? ContainerHere(part) : nullptr;
				const auto  thing = container ? Find<RE::TESObjectREFR>(part.thing) : nullptr;
				if (!thing || Count(container, part.item) || Holder(thing)) {
					continue;
				}
				const RE::NiPointer<RE::TESObjectREFR> held{ thing }, into{ container };  // alive through it
				PutInto(container, thing);
				REX::INFO("quest: {} ({:08X}) put into {:08X} at {}: {} in there", part.what, thing->GetFormID(), container->GetFormID(), Where(container), Count(container, part.item));
			}
		}

		void FoundParts(RE::TESQuest* a_bail, std::uint32_t a_which)
		{
			for (std::uint32_t i = 0; i < std::size(kParts); ++i) {
				if (a_which & (1u << i)) {
					SetObjective(a_bail, kParts[i].objective, kCompleted);
					REX::INFO("quest: {} found, objective {} completed; held as a quest item: {}", kParts[i].what, kParts[i].objective, a_bail->GetAliasedRef(kParts[i].entry).get() != nullptr);
				}
			}
		}

		// build 129: the parts are used up, "Repair the motorcycle" is completed
		void UseUpParts()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto bail = Find<RE::TESQuest>(kBail);
			if (!player || !bail) {
				return;
			}
			std::string parts;
			for (const auto& part : kParts) {
				const auto thing = Find<RE::TESObjectREFR>(part.thing);
				const auto had = Count(player, part.item);
				if (thing && had) {
					const RE::NiPointer<RE::TESObjectREFR> held{ thing };  // alive through it
					TakeFrom(player, thing);
				}
				const auto left = Count(player, part.item);
				if (left) {
					TakeKind(player, part.item, left);
				}
				parts += std::format("{} {} {}->{}{}", parts.empty() ? "" : ",", part.what, had, Count(player, part.item), left ? " (by kind)" : "");
			}
			// Build 161: hotwired, the keys' objective is done with it. The repair's was never shown then, so the game completes it without a message (629BC0).
			if (const auto keys = kParts[QuestSteps::kKeysPart].objective; StateOf(bail, keys) != kCompleted) {
				SetObjective(bail, keys, kCompleted);
				REX::INFO("quest: hotwired, without the keys; objective {} completed", keys);
			}
			if (StateOf(bail, kRepairIt) != kCompleted) {
				SetObjective(bail, kRepairIt, kCompleted);
			}
			REX::INFO("quest: the motorcycle is repaired, objective {} completed; with her:{}", kRepairIt, parts);
		}

		void Do(Step a_step, std::uint32_t a_which)
		{
			const auto small = Find<RE::TESQuest>(kSmall);
			const auto bail = Find<RE::TESQuest>(kBail);
			switch (a_step) {
			case Step::kPutOut:
				PutOut(a_which);
				break;
			case Step::kHoldParts:
				HoldParts(bail, a_which);
				break;
			case Step::kPutIn:
				PutIn(a_which);
				break;
			case Step::kFoundPart:
				FoundParts(bail, a_which);
				break;
			case Step::kStartSmall:
				REX::INFO("quest: she is in the garage or has the mechanic's tape; its small quest asked to start: {}", Start(small));
				break;
			case Step::kShowSmall:
				SetObjective(small, 10, kShown);
				if (!small->GetActive()) {
					Track(small);  // build 124: the game tracks a new quest only when it tracks no other, and the marker on the tape would be missing
				}
				if (const auto target = small->GetAliasedRef(0).get()) {
					REX::INFO("quest: \"Read the mechanic's holotape\" shown, tracked: {}; its marker on {:08X} at {}", small->GetActive(), target->GetFormID(), Where(target.get()));
				} else {
					REX::INFO("quest: \"Read the mechanic's holotape\" shown, tracked: {}; no marker, the tape isn't out there", small->GetActive());
				}
				break;
			case Step::kFinishSmall:
				SetObjective(small, 10, kCompleted);
				small->SetStage(kSmallDone);
				REX::INFO("quest: the tape is read; its small quest completed: {}", (small->data.flags & 2) != 0);
				break;
			case Step::kStartBail:
				REX::INFO("quest: \"Out on Bail\" asked to start: {}", Start(bail));
				break;
			case Step::kShowBail:
				bail->SetStage(kBailBegins);
				for (const std::uint32_t number : { 10u, 20u, 30u }) {
					SetObjective(bail, number, kShown);
				}
				for (std::uint32_t i = 0; i <= kOldBikeEntry; ++i) {
					const auto target = bail->GetAliasedRef(i).get();
					REX::INFO("quest: {} {} on {}", i < 3 ? "marker" : i < kOldBikeEntry ? "part" : "the old motorcycle,", i, target ? std::format("{:08X} at {}", target->GetFormID(), Where(target.get())) : "NOTHING");
				}
				REX::INFO("quest: \"Out on Bail\" shown, stage {}, tracked: {}", bail->currentStage, bail->GetActive());
				break;
			case Step::kShowRepair:
				{
					SetObjective(bail, kRepairIt, kShown);
					const auto target = bail->GetAliasedRef(kOldBikeEntry).get();
					REX::INFO("quest: all three parts found, \"Repair the motorcycle\" shown, its marker on {}", target ? std::format("{:08X} at {}", target->GetFormID(), Where(target.get())) : "NOTHING");
				}
				break;
			case Step::kRepaired:
				UseUpParts();
				break;
			case Step::kTakeOldAway:
				if (const auto oldBike = Find<RE::TESObjectREFR>(kTheOldBike)) {
					oldBike->Disable();
					REX::INFO("quest: the old motorcycle ({:08X}) switched off, the rideable one is seen in its place: {}", oldBike->GetFormID(), oldBike->IsDisabled());
				}
				break;
			case Step::kShowCore:
				SetObjective(bail, kFuelIt, kShown);
				REX::INFO("quest: \"Insert a fusion core\" shown");
				break;
			case Step::kFinishBail:
				SetObjective(bail, kFuelIt, kCompleted);
				bail->SetStage(kBailDone);
				{
					// Build 132: the HUD's "completed" notice waits for the quest's experience to come into the HUD (9ECA40, 9EDB20): without any it never shows, and those after it wait too.
					// The game only sends it for a quest whose start was shown (D60580, the flag 20).
					const auto experience = bail->questCompleteXPGlobal ? bail->questCompleteXPGlobal->GetValue() : 0.0f;
					REX::INFO("quest: a fusion core is in, \"Out on Bail\" completed: {}, for {:.0f} experience before her intelligence; its start was shown: {}", (bail->data.flags & 2) != 0, experience,
						(bail->data.flags & 0x20) != 0);
				}
				Holotape::GiveOnce();
				break;
			case Step::kStop:
				for (const auto quest : { small, bail }) {
					if ((quest->data.flags & 3) == 3) {
						Stop(quest);
						REX::INFO("quest: {:08X} is completed and stopped: {}", quest->GetFormID(), (quest->data.flags & 1) == 0);
					}
				}
				break;
			default:
				break;
			}
		}

		bool AllThere(bool a_tell)
		{
			std::string missing;
			const auto  check = [&](bool a_there, std::uint32_t a_id) {
                if (!a_there) {
                    missing += std::format(" {:03X}", a_id);
                }
			};
			check(Find<RE::TESObjectACTI>(kRideable), kRideable);
			check(Find<RE::TESObjectACTI>(kOldBike), kOldBike);
			check(Find<RE::BGSTerminal>(kTapeMenu), kTapeMenu);
			check(Find<RE::BGSNote>(kTape), kTape);
			check(Find<RE::TESQuest>(kSmall), kSmall);
			check(Find<RE::TESQuest>(kBail), kBail);
			if (const auto bail = Find<RE::TESQuest>(kBail); bail && !Objective(bail, kFuelIt)) {
				missing += " 813's objectives after the parts";  // build 127's Roadworthy.esp: this build's plugin needs its own
			}
			for (const auto& place : kPlaces) {
				check(Find<RE::TESObjectREFR>(place.thing), place.thing);
			}
			for (const auto& part : kParts) {
				check(Find<RE::TESBoundObject>(part.item), part.item);
				if (part.container) {
					check(Find<RE::TESObjectREFR>(part.thing), part.thing);
				}
			}
			if (a_tell) {
				REX::INFO("quest: {}", missing.empty() ? "its records are all there" : std::format("records missing from {} (an older one?), so there's no quest:{}", kFile, missing));
			}
			return missing.empty();
		}

		bool usable = false;
	}

	void Register()
	{
		usable = AllThere(true);
		const auto perk = RE::TESForm::GetFormByID<RE::BGSPerk>(kLocksmith);
		const auto name = perk ? RE::TESFullName::GetFullName(*perk) : std::string_view{};
		const auto called = name.empty() ? std::string_view{ "Locksmith" } : name;
		hotwire = std::format("Hotwire ({} 1)", called);
		needsPerk = std::format("You need the {} perk to hotwire this motorcycle.", called);
	}

	void Install()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::TESObjectACTI[0] };
		g_promptText = reinterpret_cast<PromptTextFn>(vtbl.write_vfunc(0x60, reinterpret_cast<std::uintptr_t>(&PromptTextHook)));
		const bool asKnown = reinterpret_cast<std::uintptr_t>(g_promptText) == REL::Relocation<std::uintptr_t>{ REL::ID(2198386) }.address();
		REX::INFO("hooked TESObjectACTI vfunc 0x60 (GetActivateText) for \"Hotwire\" on the old motorcycle (build 161); it was {}",
			asKnown ? "the game's own (ID 2198386)" : "NOT the game's own: another mod's hook, called on from ours");
	}

	void TerminalLine(std::uint32_t a_terminal, std::uint16_t a_line)
	{
		if (!usable) {
			return;
		}
		if (const auto menu = Find<RE::BGSTerminal>(kTapeMenu); menu && menu->GetFormID() == a_terminal) {
			readTape = true;
			REX::INFO("quest: entry {} of the mechanic's tape opened", a_line);
		}
	}

	RE::TESObjectREFR* ToRepair()
	{
		const auto offered = prompt.load();
		return offered == Prompt::kRepair || offered == Prompt::kHotwire ? Find<RE::TESObjectREFR>(kTheOldBike) : nullptr;
	}

	// The game's own lock does the same: a message from within its activation (D69FF0). What she says there comes from our topic in the plugin file, by the game itself.
	void Pressed(const RE::TESObjectREFR* a_ref)
	{
		if (prompt == Prompt::kNeedsPerk && a_ref == Find<RE::TESObjectREFR>(kTheOldBike)) {
			RE::SendHUDMessage::ShowHUDMessage(needsPerk.c_str(), nullptr, false, false);
			REX::INFO("quest: she tried to hotwire it without the perk");
		}
	}

	bool Earned()
	{
		const auto bail = usable ? Find<RE::TESQuest>(kBail) : nullptr;
		return !bail || (bail->data.flags & 2) != 0 || StateOf(bail, kRepairIt) == kCompleted;
	}

	bool GivesTape()
	{
		const auto bail = usable ? Find<RE::TESQuest>(kBail) : nullptr;
		return bail && (bail->data.flags & 3) == 1;  // it runs and isn't completed
	}

	// Driver.cpp, as she is up again: nothing can be saved from the rideable one being put there until the screen is closed, a moment before this
	void Repaired()
	{
		prompt = Prompt::kNone;
		if (const auto task = F4SE::GetTaskInterface()) {
			task->AddTask([asked = game.load()]() {
				if (asked == game) {
					UseUpParts();
				}
			});
		}
	}

	void Tick(const Bike& a_bike)
	{
		if (!usable || busy) {
			return;
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		const auto oldBike = Find<RE::TESObjectREFR>(kTheOldBike);
		if (!player || !player->GetParentCell() || !player->Get3D() || !oldBike) {
			return;
		}
		const auto       bail = Find<RE::TESQuest>(kBail);
		QuestSteps::Seen seen;
		seen.bail = Look(bail);
		const auto repairState = StateOf(bail, kRepairIt);
		const auto toPlace = ToPlace(seen.bail.ready && !seen.bail.done && repairState != kCompleted) & ~now.tried;
		seen.waiting = Waits(oldBike, kPlaces[std::size(kPlaces) - 1]);
		seen.toPlace = toPlace != 0;
		seen.hasBike = a_bike.there;
		if (seen.waiting && seen.hasBike) {
			if (!std::exchange(now.toldNotOffered, true)) {
				REX::INFO("quest: not offered, this save has the motorcycle already");
			}
			return;
		}
		seen.small = Look(Find<RE::TESQuest>(kSmall));
		seen.readTape = readTape;
		seen.hasTape = !seen.small.started && player->GetInventoryObjectCount(Find<RE::BGSNote>(kTape)) > 0;
		const auto cell = player->GetParentCell();
		seen.inGarage = !cell->IsInterior() && cell->worldSpace && cell->worldSpace->GetFormID() == kCommonwealth &&
		                QuestSteps::InGarage(player->data.location.x, player->data.location.y, player->data.location.z);
		seen.repair.done = repairState == kCompleted;
		// only until the quest is over: hotwired, she may come upon the keys in their locker later, and may keep them (build 161)
		if (seen.repair.done && !seen.bail.done && !std::exchange(now.lookedForLeft, true)) {
			for (const auto& part : kParts) {
				seen.repair.partsLeft |= Count(player, part.item) > 0;
			}
		}
		std::uint32_t toHold = 0, toPutIn = 0, found = 0;
		if (seen.bail.ready && seen.bail.shown && !seen.bail.done) {
			for (std::uint32_t i = 0; i < std::size(kParts); ++i) {
				const auto& part = seen.parts[i] = LookAt(i, player, bail);
				toHold |= part.toHold ? 1u << i : 0;
				toPutIn |= part.toPutIn ? 1u << i : 0;
				found |= part.withHer && !part.found ? 1u << i : 0;
			}
			auto& repair = seen.repair;
			repair.shown = repairState != 0;
			repair.toHold = !repair.done && !(now.triedToHold & kOldBikeBit) && !bail->GetAliasedRef(kOldBikeEntry).get();
			repair.oldStands = !oldBike->IsDisabled();
			repair.inPlace = a_bike.inPlace;
			repair.drawn = a_bike.drawn && !now.triedToTakeAway;
			repair.coreShown = StateOf(bail, kFuelIt) != 0;
			repair.fueled = a_bike.fueled;
			const auto perk = RE::TESForm::GetFormByID<RE::BGSPerk>(kLocksmith);
			repair.locksmith = perk && player->GetPerkRank(perk) > 0;
			toHold |= repair.toHold ? kOldBikeBit : 0;
		}
		Offer(QuestSteps::PromptFor(seen));
		const auto step = QuestSteps::Next(seen);
		if (step == Step::kNothing) {
			return;
		}
		std::uint32_t which = 0;  // of kPlaces or of kParts
		switch (step) {
		case Step::kPutOut:
			now.tried |= which = toPlace;
			break;
		case Step::kHoldParts:
			now.triedToHold |= which = toHold;
			break;
		case Step::kPutIn:
			now.triedToPutIn |= which = toPutIn;
			break;
		case Step::kFoundPart:
			which = found;
			break;
		case Step::kTakeOldAway:
			now.triedToTakeAway = true;
			break;
		default:
			break;
		}
		if (step == Step::kStartSmall || step == Step::kStartBail) {
			const double t = Platform::NowSeconds();
			if (t - now.startedAt < 5.0) {
				return;  // asked already
			}
			now.startedAt = t;
		} else {
			now.startedAt = -100.0;
		}
		// as an F4SE task: right after the game's own queue, off the main thread, once the world is drawn, where the game's scripts run too
		if (const auto task = F4SE::GetTaskInterface()) {
			busy = true;
			task->AddTask([step, which, asked = game.load()]() {
				if (asked == game) {
					Do(step, which);
				}
				busy = false;
			});
		}
	}

	void Forget()
	{
		++game;
		readTape = false;
		prompt = Prompt::kNone;
		now = {};
	}
}
