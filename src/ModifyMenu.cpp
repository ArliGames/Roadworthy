#include "ModifyMenu.h"

#include "Bags.h"
#include "BikeLook.h"
#include "BikeWear.h"
#include "Drawing.h"
#include "Fenders.h"
#include "FlameColors.h"
#include "Headlight.h"
#include "Junk.h"
#include "Mods.h"
#include "Perks.h"
#include "Platform.h"
#include "Saddlebags.h"

#include <set>

namespace ModifyMenu
{
	namespace
	{
		using namespace Drawing;

		constexpr const char* kMenuName = "RoadworthyModifyMenu";  // also the file's name: Interface\RoadworthyModifyMenu.swf

		// the first list: the parts in BikeLook's order, then the headlight (build 76), the saddlebags (build 185) and the fusion core
		constexpr std::array kPartNames{ "Body Panels", "Trim", "Engine", "Frame", "Fork and Handlebars", "Wheels", "Headlight", "Flame Color", "Saddlebags", "Fenders", "Fusion Core" };
		static_assert(kPartNames.size() == kCoreLine + 1);

		// build 222: the mod slots of a part that wears, in their order in its list
		enum Slot : int { kNoSlot = -1, kModelSlot, kFinishSlot, kMiscSlot, kSlots };  // build 226: Misc, on the parts there is a mod for
		constexpr std::array<const char*, kSlots> kSlotNames{ "Model", "Finish", "Misc" };

		// The prompt and the plugin's frame update run on the main thread. The menu itself doesn't: the game runs its menu
		// system on whichever helper thread is free, one at a time (build 44's log), so what both sides use is atomic.
		RE::ObjectRefHandle g_bike;  // the bike while it can be modified, empty when it can't; only Update writes it (four bytes)
		bool                g_registered{ false };
		std::atomic<bool>   g_open{ false };
		std::atomic<float>  g_core{ -1.0f };  // the charge of the bike's fusion core, percent; negative = none in it
		CoreWork            g_cores{};        // what Driver.cpp does about cores; set once, before the first screen
		std::atomic<std::shared_ptr<const std::vector<CarriedCores>>> g_carried;  // the ones she carries
		std::atomic<bool>   g_failed{ false };  // the screen couldn't be made: don't offer it again this session
		// Build 49: she kneels down at the bike first and gets up again afterwards. The screen is open from the moment X is pressed until
		// she's back on her feet, so nothing can be saved halfway; the list is only there while she's down.
		std::atomic<bool>   g_list{ false };       // the list is to be seen
		std::atomic<int>    g_flame{ -1 };         // build 193: the flame's colour the player is on in their list, -1 while that isn't open
		std::atomic<int>    g_line{ -1 };          // the chosen line of the list of parts, -1 while the finishes of one are listed
		std::atomic<bool>   g_pointer{ false };    // build 243: the mouse's pointer is on the list
		std::atomic<bool>   g_leaving{ false };    // the player has closed the list: Driver.cpp closes the screen once she's up
		std::atomic<bool>   g_closing{ false };    // the screen has been told to close (that takes the game a frame or two)
		std::atomic<bool>   g_noList{ false };     // build 129: it is open, or about to be, only for the quest's repair
		double              g_leftAt{ 0.0 };       // when Update saw that (main thread), s; 0 = it hasn't

		// Build 48: building something is asked for by the screen and done on the main thread, where her inventory is changed.
		// Build 55: repairing too.
		struct Order
		{
			enum State : std::uint8_t { kNone, kAsked, kDone, kRefused };
			enum What : std::uint8_t { kFit, kRepair, kModel, kMisc };
			State         state{ kNone };
			std::uint8_t  part{ 0 };   // a line of the list of parts: a BikeLook::Part, kHeadlightLine, kFlameLine, kBagsLine or kCoreLine
			BikeLook::Fit fit;         // what goes on that part; for the headlight, finish is the type, for the saddlebags the kind; for kModel the model
			std::int16_t  charge{ 0 };  // which core goes in, by the charge it shows; 0 = none, it only comes out
			What          what{ kFit };     // kRepair: that part is only repaired; build 222: kModel: another model of it goes on; build 226: kMisc: that mod (fit.finish)
		};
		static_assert(sizeof(Order) == 8);  // in one piece for both threads
		std::atomic<Order>                                        g_order{};
		std::array<std::atomic<int>, BikeLook::kComponents>       g_have{};     // how many of each component there are for the bike: hers and her settlement's
		std::atomic<std::uint32_t>                                g_counted{ 0 };  // goes up when one of them changes, or the cores she carries
		std::array<std::string, BikeLook::kComponents>            g_names;      // theirs in the game's language; written once, before the first screen
		std::array<std::string, Perks::kPerks>                    g_perkNames;  // "Science! 1", in the game's language; written once, as g_names
		std::atomic<int>                                          g_weight{ 0 };         // build 185: what is in the saddlebags, as shown
		std::atomic<std::uint64_t>                                g_things{ 0 };         // and how many things

		// ------------------------------------------------------------------ sounds
		// Build 56: the ones of the game's workbenches, played in the same places and by the same means.

		// one of the game's menu sounds, by its record's name; from whichever thread the menu runs on, as the game's menus do
		void Sound(const char* a_name) { RE::UIUtils::PlayMenuSound(a_name); }
		constexpr const char* kSoundShow = "UIModsMenuEnter";
		constexpr const char* kSoundClose = "UIModsMenuExit";
		constexpr const char* kSoundMove = "UIMenuFocus";
		constexpr const char* kSoundOK = "UIMenuOK";
		constexpr const char* kSoundBack = "UIMenuCancel";  // also for what can't be done
		constexpr const char* kSoundSwitch = "UIMenuPrevNext";

		// Something is built or repaired (main thread only). What the station does (ExamineMenu::ConsumeSelectedItems, B281F0 and B29050): a
		// loop plays, over it one sound for each component used, a quarter of a second apart and the last of the price first, and the
		// loop ends together with the last of them.
		class WorkSounds
		{
		public:
			void Start(std::span<const BikeLook::Need> a_price)
			{
				StopLoop();
				for (const auto& n : a_price) {
					waiting.push_back(n.what);
				}
				if (!waiting.empty()) {
					Begin(RE::TESForm::GetFormByID<RE::BGSSoundDescriptorForm>(0x0010818A), loop);  // UIModsBuildPartLPM
					next = Platform::NowSeconds() + kApart;
				}
			}

			void Update()
			{
				const double now = Platform::NowSeconds();
				if (waiting.empty() || now < next) {
					return;
				}
				const auto         component = RE::TESForm::GetFormByID<RE::BGSComponent>(BikeLook::kComponentForms[waiting.back()]);
				RE::BSSoundHandle  used;
				const bool         plays = Begin(component ? component->craftingUseSound : nullptr, used, waiting.size() == 1);
				waiting.pop_back();
				next = now + kApart;
				if (waiting.empty() && !plays) {
					StopLoop();
				}
			}

			// the list is closed
			void Stop()
			{
				waiting.clear();
				StopLoop();
			}

		private:
			static constexpr double kApart = 0.25;  // the game's uModConsumptionSoundTime:Interface

			bool Begin(RE::BGSSoundDescriptorForm* a_sound, RE::BSSoundHandle& a_handle, bool a_endsLoop = false)
			{
				const auto audio = RE::BSAudioManager::GetSingleton();
				if (!a_sound || !audio || !audio->GetSoundHandle(a_handle, static_cast<RE::BSISoundDescriptor*>(a_sound), 0.0f, 0x10)) {
					return false;
				}
				if (a_endsLoop) {
					// the game's own "tell me when it has ended"; with the loop's number, so it can only ever stop this one
					using ended_t = void (*)(void*, int);
					using tell_t = void (*)(RE::BSSoundHandle*, ended_t, void*);
					static REL::Relocation<tell_t> tell{ REL::ID(2267071) };
					tell(&a_handle, [](void* a_loop, int) { Halt(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(a_loop))); },
						reinterpret_cast<void*>(static_cast<std::uintptr_t>(loop.soundID)));
				}
				return a_handle.Play();
			}

			static void Halt(std::uint32_t a_sound)
			{
				RE::BSSoundHandle h;
				h.soundID = a_sound;
				if (h.IsValid()) {
					h.Stop();
				}
			}

			void StopLoop()
			{
				Halt(loop.soundID);
				loop = {};
			}

			RE::BSSoundHandle        loop;
			std::vector<std::size_t> waiting;  // components that haven't been heard yet, the next one at the end
			double                   next{ 0.0 };
		};
		WorkSounds g_work;

		void Show(bool a_show)
		{
			if (const auto queue = RE::UIMessageQueue::GetSingleton()) {
				queue->AddMessage(RE::BSFixedString(kMenuName), a_show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
			}
		}

		// ------------------------------------------------------------------ the junk (main thread only; Junk.cpp)

		RE::TESForm* ComponentForm(std::size_t a_which) { return RE::TESForm::GetFormByID(BikeLook::kComponentForms[a_which]); }

		void CountCores()
		{
			const auto before = g_carried.load();
			auto       now = g_cores.carried();
			if (!before || *before != now) {
				g_carried = std::make_shared<const std::vector<CarriedCores>>(std::move(now));
				++g_counted;
			}
		}

		// build 185: what is in the saddlebags
		void CountBags()
		{
			const auto held = Saddlebags::Look();
			const int  weight = Saddlebags::Shown(held.weight);
			bool       changed = g_weight.exchange(weight) != weight;
			changed = g_things.exchange(held.things) != held.things || changed;
			if (changed) {
				++g_counted;
			}
		}

		// Counts her junk and, if a_storages, what her settlement has where the bike stands (build 69). The settlement's is counted when the
		// list opens and when something is paid, hers also in between. Returns the storages it has looked up.
		std::vector<Junk::Ref> CountJunk(bool a_storages)
		{
			static std::array<int, BikeLook::kComponents> stored{};
			std::vector<Junk::Ref>                        storages;
			const auto                                    player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return storages;
			}
			if (a_storages) {
				const double began = Platform::NowSeconds();
				storages = Junk::Storages(g_bike.get().get());
				for (std::size_t i = 0; i < stored.size(); ++i) {
					stored[i] = 0;
					for (const auto& storage : storages) {
						stored[i] += Junk::CountOf(storage.get(), i);
					}
				}
				static std::size_t before = 0;
				if (!storages.empty() || before) {
					REX::INFO("modify screen: {} settlement storages can pay ({:.1f} ms to look and count)", storages.size(), (Platform::NowSeconds() - began) * 1000.0);
				}
				before = storages.size();
			}
			bool changed = false;
			for (std::size_t i = 0; i < BikeLook::kComponents; ++i) {
				const int n = stored[i] + Junk::CountOf(player, i);
				changed = g_have[i].exchange(n) != n || changed;
			}
			if (g_names[0].empty()) {
				for (std::size_t i = 0; i < BikeLook::kComponents; ++i) {
					const auto form = ComponentForm(i);
					g_names[i] = form ? std::string{ RE::TESFullName::GetFullName(*form) } : "?";
				}
				for (std::size_t i = 0; i < Perks::kPerks; ++i) {
					const auto perk = RE::TESForm::GetFormByID<RE::BGSPerk>(Perks::kAll[i].form);
					g_perkNames[i] = std::format("{} {}", perk ? RE::TESFullName::GetFullName(*perk) : std::string_view{ Perks::kAll[i].name }, Perks::kAll[i].rank);
				}
			}
			std::uint32_t perks = 0;  // build 76: Science! for the headlights; build 222: all that something asks for
			for (std::size_t i = 0; i < Perks::kPerks; ++i) {
				const auto perk = RE::TESForm::GetFormByID<RE::BGSPerk>(Perks::kAll[i].form);
				perks |= perk && player->GetPerkRank(perk) > 0 ? 1u << i : 0u;
			}
			if (const auto before = Perks::has.exchange(perks); before != perks) {
				changed = true;
				std::string names;
				for (std::size_t i = 0; i < Perks::kPerks; ++i) {
					names += perks & (1u << i) ? std::format("{}{}", names.empty() ? "" : ", ", g_perkNames[i]) : "";
				}
				REX::INFO("modify screen: her perks that something here asks for: {}", names.empty() ? "none" : names);
			}
			if (changed) {
				++g_counted;
			}
			return storages;
		}

		// Build 201: which issues of Hot Rodder she has read, by the stages reading them sets; the game's own question, the same its conditions ask
		// (GetStageDone). It only looks. Main thread, as the screen opens.
		void ReadIssues()
		{
			using done_t = bool (*)(const RE::TESQuest*, std::uint16_t);
			static REL::Relocation<done_t> done{ REL::ID(2207744) };
			const auto                     quest = RE::TESForm::GetFormByID<RE::TESQuest>(BikeLook::kPerksQuest);
			std::uint32_t                  known = 0;
			std::string                    names;
			for (std::size_t i = 0; i < std::size(BikeLook::kIssues); ++i) {
				if (quest && done(quest, BikeLook::kIssues[i].stage)) {
					known |= 1u << i;
					names += std::format("{}{}", names.empty() ? "" : ", ", BikeLook::kIssues[i].name);
				}
			}
			static bool told = false;
			if (BikeLook::issuesRead.exchange(known) != known || !std::exchange(told, true)) {
				REX::INFO("modify screen: Hot Rodder issues read: {}{}", names.empty() ? "none" : names, quest ? "" : " (their quest isn't there)");
			}
		}

		bool Affordable(std::span<const BikeLook::Need> a_price)
		{
			return std::ranges::all_of(a_price, [](const auto& n) { return g_have[n.what] >= n.count; });
		}

		// build 76: a headlight type that costs something also needs Science!
		bool Buildable(std::size_t a_type)
		{
			const auto price = Headlight::PriceOf(a_type);
			return Affordable(price) && (price.empty() || !Headlight::NeedsScience(a_type) || Perks::Has(Perks::kScience1));
		}

		// build 222: a model of a part, one that is hers or one she can build
		bool ModelObtainable(std::size_t a_part, std::size_t a_model)
		{
			return BikeLook::Owned(a_part, a_model) || (Affordable(BikeLook::CostOf(a_part, a_model)) && std::ranges::all_of(BikeLook::ModelPerks(a_model), Perks::Has));
		}

		// build 226: a mod for the Misc slot, one that is hers or one she can build
		bool ModObtainable(std::uint8_t a_mod) { return Mods::Hers(a_mod) || (Affordable(Mods::kKinds[a_mod].cost) && Perks::Has(Mods::kKinds[a_mod].perk)); }

		// build 148: whether a part's finish can be had: paid for, and for plating the pre-war part it goes over
		std::string Describe(std::size_t a_part, const BikeLook::Fit& a_fit);
		bool Obtainable(std::size_t a_part, std::size_t a_finish) { return !BikeLook::NeedsPreWar(a_part, a_finish) && Affordable(BikeLook::PriceOf(a_part, a_finish)); }

		// does what the screen asked for: counts once more, takes the components, puts the part on or repairs it
		void Serve()
		{
			auto order = g_order.load();
			if (order.state != Order::kAsked) {
				return;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!g_bike || !player) {
				g_order = Order{};
				return;
			}
			if (order.part == kCoreLine) {
				const auto core = g_cores.change(order.charge);
				if (core) {
					g_core = *core;
				}
				CountCores();
				order.state = core ? Order::kDone : Order::kRefused;
				g_order = order;
				return;
			}
			const bool bags = order.part == kBagsLine;
			if (bags && Bags::PriceOf(order.fit.finish).empty()) {
				// another kind that is hers, or none: asked once more here, where nothing can get into them meanwhile
				const auto held = Saddlebags::Look();
				const bool can = Bags::CanFit(order.fit.finish, held.things);
				if (can) {
					Bags::Fit(order.fit.finish);
				}
				REX::INFO("modify screen: saddlebags {} ({} things in them)", can ? std::format("fitted: {}", Bags::kPairs[order.fit.finish].name) : "not taken off", held.things);
				CountBags();
				order.state = can ? Order::kDone : Order::kRefused;
				g_order = order;
				return;
			}
			const auto storages = CountJunk(true);
			const bool lamp = order.part == kHeadlightLine, flame = order.part == kFlameLine, mends = order.what == Order::kRepair, model = order.what == Order::kModel, misc = order.what == Order::kMisc;
			const auto done = mends ? "repaired" : "built";
			const auto repair = mends ? BikeWear::PriceOf(order.part) : std::vector<BikeLook::Need>{};
			const auto price = mends        ? std::span<const BikeLook::Need>{ repair } :
			                   model        ? BikeLook::ModelPrice(order.part, order.fit.finish) :
			                   misc         ? Mods::PriceOf(order.fit.finish) :
			                   lamp         ? Headlight::PriceOf(order.fit.finish) :
			                   flame        ? Flame::PriceOf(order.fit.finish) :
			                   bags         ? Bags::PriceOf(order.fit.finish) :
			                                  BikeLook::PriceOf(order.part, order.fit.finish);
			if (!Affordable(price) || (lamp && !Buildable(order.fit.finish)) || (model && !ModelObtainable(order.part, order.fit.finish)) || (misc && !ModObtainable(order.fit.finish)) || (!mends && !model && !misc && !lamp && !flame && !bags && !Obtainable(order.part, order.fit.finish))) {
				REX::INFO("modify screen: {} not {}, the components are gone{}", kPartNames[order.part], done, !Affordable(price) ? "" : lamp || model || misc ? " (or a perk)" : " (or the pre-war part)");
				order.state = Order::kRefused;
				g_order = order;
				return;
			}
			std::array<int, BikeLook::kComponents> before{};
			std::ranges::transform(g_have, before.begin(), [](const auto& n) { return n.load(); });
			const auto  whose = Junk::Pay(storages, player, price);
			CountJunk(true);
			std::string taken;
			bool        exact = true;
			for (std::size_t i = 0; i < before.size(); ++i) {
				const auto need = std::ranges::find(price, i, [](const auto& n) { return static_cast<std::size_t>(n.what); });
				const int  want = need != price.end() ? need->count : 0, gone = before[i] - g_have[i];
				exact = exact && gone == want;
				if (want || gone) {
					taken += std::format(" {} {}->{} (cost {})", g_names[i], before[i], g_have[i].load(), want);
				}
			}
			taken += whose;
			if (mends) {
				taken += std::format("; it was at {} %", BikeWear::Shown(order.part));
				BikeWear::Of(order.part) = 0.0f;
				BikeWear::Renew(order.part);
			} else if (model) {  // a new part, whole; the one that comes off stays hers as it is
				taken = std::format(" (Model {}, instead of {} at {} %):{}", BikeLook::kModelNames[order.fit.finish], BikeLook::kModelNames[BikeLook::models.load()[order.part]], BikeWear::Shown(order.part), taken);
				BikeLook::FitModel(order.part, order.fit.finish);
				BikeWear::Of(order.part) = 0.0f;
				BikeWear::Renew(order.part);
			} else if (misc) {
				taken = std::format(" (Misc: {}, instead of {}):{}", Mods::kKinds[order.fit.finish].name, Mods::kKinds[Mods::On(order.part)].name, taken);
				Mods::Fit(order.part, order.fit.finish);
			} else if (lamp) {
				taken = std::format(" {}:{}", Headlight::kKinds[order.fit.finish].name, taken);
				Headlight::built |= 1u << order.fit.finish;
				Headlight::fitted = order.fit.finish;
			} else if (flame) {
				taken = std::format(" {}:{}", Flame::kKinds[order.fit.finish].name, taken);
				Flame::Fit(order.fit.finish);
			} else if (bags) {
				taken = std::format(" {}:{}", Bags::kPairs[order.fit.finish].name, taken);
				Bags::Fit(order.fit.finish);
			} else {
				auto look = BikeLook::fitted.load();
				look[order.part] = order.fit;
				if (order.part == BikeLook::kTrim) {
					BikeLook::built |= 1u << BikeLook::kTrim;
				}
				BikeLook::fitted = look;
				BikeLook::shown = look;
			}
			REX::INFO("modify screen: {} {}{}:{}", kPartNames[order.part], done, mends || model || misc || lamp || flame || bags ? "" : std::format(" ({})", Describe(order.part, order.fit)), taken);
			g_work.Start(price);
			if (!exact) {
				REX::WARN("modify screen: what was taken isn't what it costs");
			}
			order.state = Order::kDone;
			g_order = order;
		}

		// ------------------------------------------------------------------ the second button

		class PromptHelper;

		// one thing that can be done with the object being looked at (the game's own layout)
		struct Choice
		{
			RE::BSString  text;             // 00
			PromptHelper* user{ nullptr };  // 10  counted
			std::int32_t  index{ 0 };       // 18
			bool          enabled{ true };  // 1C
		};
		static_assert(sizeof(Choice) == 0x20);
		static_assert(offsetof(Choice, user) == 0x10 && offsetof(Choice, index) == 0x18 && offsetof(Choice, enabled) == 0x1C);

		// IMultiActivateUser in the game: the order of the functions and the place of the counter are fixed
		class PromptHelper
		{
		public:
			virtual ~PromptHelper() = default;  // 00

			// 01: the object being looked at (called before the choices are collected, on every check)
			virtual void OnLookAt(const RE::ObjectRefHandle& a_ref)
			{
				atBike = g_bike && !g_open && !g_failed && !g_noList && a_ref == g_bike;
				atBags = atBike && Bags::fitted != Bags::kNone && Saddlebags::LookedAt(g_bike.get().get());  // build 184; 185: only with bags on it
			}

			// 02: what button a_index (0 = Activate, 1 = the second one, up to 3) would do; left alone = nothing
			virtual void GetChoice(std::uint32_t a_index, Choice& a_out)
			{
				if (!atBike || a_index > 1) {
					return;
				}
				a_out.text.Set(a_index == 0 ? "Ride" : atBags ? "Saddlebags" : "Modify", 0);
				a_out.user = this;
				_InterlockedIncrement(&refs);
			}

			// 03: that button was pressed and let go
			virtual void Press(std::uint32_t a_index)
			{
				const auto bike = g_bike.get();
				const auto player = RE::PlayerCharacter::GetSingleton();
				if (!bike || !player || g_open) {
					return;
				}
				if (a_index == 0) {
					bike->ActivateRef(player, nullptr, 1, false, false, false);  // what Activate does without a second button
				} else if (a_index == 1 && atBags) {
					Saddlebags::Open(bike.get());
				} else if (a_index == 1) {
					REX::INFO("modify screen: button pressed at the bike");
					CountJunk(true);
					CountCores();
					CountBags();
					ReadIssues();
					g_list = false;
					g_leaving = false;
					g_leftAt = 0.0;
					g_closing = false;
					Show(true);
				}
			}

			volatile long refs{ 2 };  // 08  the list's reference, and one that is never let go: the game must not free this
			bool          atBike{ false };
			bool          atBags{ false };  // build 184: at one of its saddlebags
		};
		static_assert(offsetof(PromptHelper, refs) == 0x08);

		// MultiActivateManager: made when the game starts its interface, freed when it quits
		void JoinPrompt()
		{
			static bool joined = false;
			if (joined) {
				return;
			}
			static REL::Relocation<std::byte**> singleton{ REL::ID(4803374) };
			const auto                          manager = *singleton;
			if (!manager) {
				return;
			}
			auto& helpers = *reinterpret_cast<RE::BSTArray<PromptHelper*>*>(manager + 0x20);
			static const auto helper = new PromptHelper;
			helpers.push_back(helper);
			joined = true;
			REX::INFO("modify screen: second button ready (helper {} in the game's list)", helpers.size());
		}

		// ------------------------------------------------------------------ drawing

		// The stage is 1280 x 720. Sizes and distances are measured from Arli's screenshot of the power armor station. Build 49: the
		// window stands at the left edge, as wide as its list, so the bike can be seen beside it; what a finish costs is under the
		// list, and the space above the window is kept free for a table of numbers later on.
		constexpr double kLeft = 56.0, kRight = 416.2, kTop = 314.7, kLine = 1.35, kCorner = 6.6;
		constexpr double kPartsBottom = 532.1, kBottom = 632.7;  // the lower edge around the parts, and with room for what something costs
		constexpr double kTitleSize = 25.0, kTitleX = 640.0, kTitleBase = 86.7;
		constexpr double kHeadSize = 23.3, kHeadX = 69.8, kHeadGap = 1.6, kHeadStep = 27.4, kHeadLeft = 66.7;
		constexpr double kAboveAlpha = 0.77;  // the heading of the list one came from
		constexpr double kBarX = 61.1, kBarWidth = 350.0, kRowHeight = 28.0, kRowText = 18.8, kRowX = 77.4;
		constexpr double kValueText = 16.0, kValueRight = 401.4, kValueWidth = 250.0;
		constexpr double kFinishRight = 353.0;  // in the lists of parts and models: what is on them, or the model's name, ends here, their condition stands at kValueRight
		constexpr double kChoicesY = 340.1;  // where the first row starts (build 76: in the list of parts too; up to 75 it had seven rows from 325.4)
		constexpr double kMarkX = 65.7, kMarkSize = 6.9;      // the small square at what is fitted
		constexpr double kMoreX = 79.6, kMoreUp = 326.0, kMoreDown = 509.7, kArrowHeight = 12.1;  // the double arrows when the list goes on
		constexpr double kHintSize = 18.0, kHintGlyph = 20.0, kHintDown = 41.9, kHintGap = 5.3, kHintSpace = 25.0;  // the buttons, under the window's lower edge
		constexpr double kHookDown = 19.3, kHookHeight = 32.0, kHookLine = 2.0, kHookArm = 6.2, kHookSpace = 9.2;   // the brackets around them
		constexpr double kNeedSize = 16.7, kNeedX = 66.0, kNeedBase = 541.7;  // "REQUIRES:" and the boxes under it, two side by side
		constexpr double kNeedBoxX = 61.1, kNeedBoxY = 547.7, kNeedBoxWidth = 172.5, kNeedBoxHeight = 23.6, kNeedStep = 26.3, kNeedStepX = 177.5, kNeedText = 15.75, kNeedTextIn = 14.0;
		constexpr double kNeedShade = 0.16;  // how bright their boxes are
		constexpr double kBenefitStep = 24.0;  // build 75: the line about a pre-war part stands where "REQUIRES:" did, and that moves down this much
		constexpr double kDim = 0.5;         // what there isn't enough of, and what can't be built for that reason
		constexpr int    kRows = 6;  // what is seen of a list; the double arrows say it goes on

		// a line of the box in one piece with the short ticks at its ends; a_y is its outer edge, the ticks point down (1) or up (-1)
		Outline Line(double a_from, double a_to, double a_y, int a_way, bool a_tickLeft, bool a_tickRight)
		{
			const double thick = a_y + a_way * kLine, tick = a_y + a_way * kCorner;
			Outline      o{ { a_from, a_y }, { a_to, a_y } };
			if (a_tickRight) {
				o.insert(o.end(), { { a_to, tick }, { a_to - kLine, tick }, { a_to - kLine, thick } });
			} else {
				o.push_back({ a_to, thick });
			}
			if (a_tickLeft) {
				o.insert(o.end(), { { a_from + kLine, thick }, { a_from + kLine, tick }, { a_from, tick } });
			} else {
				o.push_back({ a_from, thick });
			}
			return o;
		}

		// a bracket around the buttons in one piece; its arms point right (1) or left (-1)
		Outline Hook(double a_x, double a_top, int a_way)
		{
			const double in = a_x + a_way * kHookLine, arm = a_x + a_way * kHookArm, low = a_top + kHookHeight;
			return { { a_x, a_top }, { arm, a_top }, { arm, a_top + kHookLine }, { in, a_top + kHookLine }, { in, low - kHookLine }, { arm, low - kHookLine }, { arm, low }, { a_x, low } };
		}

		// the station's double arrow: the list goes on this way
		bool AddMore(Movie& a_movie, Value& a_parent, Value& a_shape, double a_y, bool a_up)
		{
			constexpr std::array<Point, 6> arrow{ { { 0.0, 1.3 }, { 1.6, 0.0 }, { 6.4, 3.9 }, { 11.2, 0.0 }, { 12.8, 1.3 }, { 6.4, 6.8 } } };
			constexpr double               step = 5.3, height = kArrowHeight;
			std::vector<Outline>           both(2);
			for (int i = 0; i < 2; ++i) {
				for (const auto& p : arrow) {
					const double y = p[1] + i * step;
					both[i].push_back({ kMoreX + p[0], a_y + (a_up ? height - y : y) });
				}
			}
			return AddShape(a_movie, a_parent, a_shape, kWhite, both);
		}

		// where the box of the a_which-th thing a finish costs is: two side by side, then the next line
		constexpr Point NeedBox(std::size_t a_which, double a_down = 0.0) { return { kNeedBoxX + (a_which % 2) * kNeedStepX, kNeedBoxY + a_down + (a_which / 2) * kNeedStep }; }

		// Build 75: what a pre-war part is good for (BikeWear.h), on a line under the list; build 222: what its model is. Nothing for the part as it was found or
		// the trim.
		const char* Benefit(std::size_t a_part, std::size_t a_model, bool a_short = false)
		{
			if (a_model == BikeLook::kModelA || a_model >= BikeLook::kModels || !BikeLook::HasModels(a_part)) {
				return "";
			}
			constexpr const char* takes[][3]{
				{ "Takes half the damage", "Takes half the damage, cores last 50% longer", "Half the damage, cores last 50% longer" },
				{ "Takes 40% of the damage", "Takes 40% of the damage, cores last 50% longer", "40% of the damage, cores last 50% longer" },
				{ "Takes 30% of the damage", "Takes 30% of the damage, cores last 50% longer", "30% of the damage, cores last 50% longer" },
			};
			static_assert(std::size(takes) == BikeLook::kModels - 1);
			return takes[a_model - 1][a_part != BikeLook::kEngine ? 0 : a_short ? 2 : 1];
		}

		std::string Upper(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
			}
			return out;
		}

		// "Midnight Blue, Waxed"
		std::string Describe(std::size_t a_part, const BikeLook::Fit& a_fit)
		{
			const auto& finish = BikeLook::FinishesOf(a_part)[a_fit.finish];
			const auto  shine = finish.shine[a_fit.shine];
			return shine ? std::format("{}, {}", finish.name, shine) : std::string{ finish.name };
		}

		bool GamepadInUse()
		{
			const auto devices = RE::BSInputDeviceManager::GetSingleton();
			return devices && devices->IsGamepadConnected();
		}

		// ------------------------------------------------------------------ the screen

		class Screen final : public RE::GameMenuBase
		{
		public:
			Screen()
			{
				using F = RE::UI_MENU_FLAGS;
				// like the power armor station: the game goes on, no pause menu and no saving while it's open, menu
				// buttons instead of the game's, drawn in the HUD's colour
				menuFlags.set(F::kUsesMenuContext, F::kDisablePauseMenu, F::kCustomRendering);
				depthPriority = RE::UI_DEPTH_PRIORITY::kTerminal;
				inputContext = RE::UserEvents::INPUT_CONTEXT_ID::kVirtualController;  // X, Y, shoulders, triggers, stick clicks
				menuHUDMode = RE::HUDModeType("InspectMode");                          // the station's: hides the rest of the HUD
				ready = Load() && Draw();
				if (!ready) {
					g_failed = true;
					REX::ERROR("modify screen: couldn't be made (is Data\\Interface\\{}.swf there?); it won't be offered again this session", kMenuName);
				}
			}

			// everything that points into the movie goes before the movie does
			~Screen() override
			{
				KnowStart(false);
				shaderFXObjects.clear();
				filterHolder.reset();
				back.reset();
				for (auto& r : rows) {
					r = {};
				}
				for (auto& h : hints) {
					h = {};
				}
				for (auto& n : needs) {
					n = {};
				}
				for (const auto v : { &frame, &head, &above, &partHead, &partHeadText, &partHeadLines, &benefit, &bar, &markLight, &markDark, &moreUp, &moreDown, &needHead, &needBoxes, &hooks, &menuObj }) {
					*v = Value();
				}
				REX::INFO("modify screen: freed");
			}

			RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_message) override
			{
				if (*a_message.type == RE::UI_MESSAGE_TYPE::kShow && !ready) {
					return RE::UI_MESSAGE_RESULTS::kIgnore;  // never reaches the screen
				}
				return GameMenuBase::ProcessMessage(a_message);
			}

			void OnAddedToMenuStack() override
			{
				GameMenuBase::OnAddedToMenuStack();
				held = 0;
				closeDown = false;
				pointer = g_pointer = false;
				pressed = kNothing;
				if (!Waiting()) {
					g_order = Order{};
				}
				KnowStart(true);
				g_open = true;
				REX::INFO("modify screen: open");
			}

			void OnRemovedFromMenuStack() override
			{
				GameMenuBase::OnRemovedFromMenuStack();
				KnowStart(false);
				ShowFitted();
				g_line = g_flame = -1;
				g_open = false;
				g_noList = false;
				REX::INFO("modify screen: closed");
			}

			void AdvanceMovie(float a_delta, std::uint64_t a_time) override
			{
				if (g_list != seen) {
					seen = !seen;
					menuObj.SetMember("visible", Value(seen));
					if (seen) {
						Sound(kSoundShow);
					}
				}
				// build 243: the pointer goes with the list
				if (const bool on = seen && !g_leaving && !GamepadInUse(); on != pointer) {
					ShowPointer(on);
				}
				if (pointer) {
					Point();
				}
				// what the main thread has done about the last order
				if (const auto state = g_order.load().state; state == Order::kDone || state == Order::kRefused) {
					g_order = Order{};
					if (state == Order::kDone && part >= 0) {
						Leave();
					} else {
						Refresh();
					}
				} else if (counted != g_counted) {
					Refresh();  // she has more or less of something than the screen says
				}
				// a direction held down keeps moving, like the game's lists
				if (held != 0) {
					wait -= a_delta;
					if (wait <= 0.0f) {
						wait = 0.12f;
						Move(held);
					}
				}
				g_line = part < 0 ? row : AtSlots() || AtModels() || AtMisc() ? part : -1;
				g_flame = AtFlame() ? row : -1;
				GameMenuBase::AdvanceMovie(a_delta, a_time);
			}

			bool ShouldHandleEvent(const RE::InputEvent* a_event) override
			{
				return a_event && *a_event->handled != RE::InputEvent::HANDLED_RESULT::kStop &&
				       (*a_event->eventType == RE::INPUT_EVENT_TYPE::kButton || *a_event->eventType == RE::INPUT_EVENT_TYPE::kThumbstick);
			}

			void OnButtonEvent(const RE::ButtonEvent* a_event) override
			{
				// the button's name even if something has switched the menu buttons off (QUserEvent says "DISABLED" then, which is
				// how build 44 locked itself in): whatever else is going on, the screen can always be closed
				const std::string_view name{ a_event->QRawUserEvent().c_str() };
				const bool             down = a_event->QJustPressed(), up = !a_event->QPressed();
				if (pointer && OnMouse(a_event, down, up)) {
					return;
				}
				const bool             leave = name == "Cancel"sv || name == "Start"sv;
				if (!g_list && !leave) {
					held = 0;  // there is no list to move in yet, or any more
				} else if (const int way = WayOf(name); way != 0) {
					if (down) {
						Hold(way);
					} else if (up && held == way) {  // letting go of W while S is already down doesn't stop S
						held = 0;
					}
				} else if (name == "Accept"sv || name == "Activate"sv) {  // A and Enter; build 164 (Arli): E too, or whatever the player has on Activate
					if (down) {
						Choose();
					}
				} else if (name == "XButton"sv) {  // X and R
					if (down) {
						Second();
					}
				} else if (leave) {  // B and Tab; Start and Esc
					// on letting go, as the game's menus do: the game itself never sees half a press of the button
					if (down) {
						closeDown = true;
					} else if (up && closeDown) {
						closeDown = false;
						if (name == "Start"sv) {
							AskToClose("Start or Esc");
						} else {
							Back("B or Tab");
						}
					}
				}
			}

			void OnThumbstickEvent(const RE::ThumbstickEvent* a_event) override
			{
				if (a_event->idCode != RE::ThumbstickEvent::kLeft || a_event->currDir == stick) {
					return;
				}
				stick = a_event->currDir;
				if (!g_list) {
					held = 0;
				} else if (stick == RE::DIRECTION_VAL::kUp || stick == RE::DIRECTION_VAL::kDown) {
					Hold(stick == RE::DIRECTION_VAL::kUp ? -1 : 1);
				} else {
					held = 0;
				}
			}

		private:
			// The arrow keys and the D-pad, and since build 163 (Arli) W and S. In the button sets this screen has on there is nothing on those two, so they
			// come by the names they have while playing: whatever keys the player has set for walking forward and back.
			static int WayOf(std::string_view a_name)
			{
				return a_name == "Up"sv || a_name == "Forward"sv ? -1 : a_name == "Down"sv || a_name == "Back"sv ? 1 : 0;
			}

			// Build 243: the mouse, as at the game's workbenches (ExamineMenu.swf, BSScrollingList): the pointer going onto a line chooses it, a click is
			// Enter, the wheel moves a list that goes on by a line, and the arrows and the buttons under the window can be clicked. What can be under
			// the pointer: a line of the list by its number, and these.
			enum Under : int { kNothing = -1, kArrowUp = -2, kArrowDown = -3, kFirstHint = -4 };  // then the other buttons, downwards

			// The game shows its pointer while the topmost menu asks for it. The workbenches have the game switch that by whether a controller is in
			// use (kUpdateUsesCursor); here it also goes with the list, which isn't there while she gets up and in the quest's repair.
			void ShowPointer(bool a_on)
			{
				pointer = g_pointer = a_on;
				pressed = kNothing;
				UpdateFlag(RE::UI_MENU_FLAGS::kUsesCursor, a_on);
				if (const auto ui = RE::UI::GetSingleton()) {
					ui->RefreshCursor();
				}
				if (a_on) {
					mouse = { Number(menuObj, "mouseX"), Number(menuObj, "mouseY") };  // where it happens to stand means nothing yet
				}
				REX::INFO("modify screen: the mouse's pointer {}", a_on ? "shown" : "gone");
			}

			int UnderPointer() const
			{
				const auto in = [this](double a_x, double a_y, double a_width, double a_height) { return mouse[0] >= a_x && mouse[0] < a_x + a_width && mouse[1] >= a_y && mouse[1] < a_y + a_height; };
				if (in(kBarX, kChoicesY, kBarWidth, kRows * kRowHeight)) {
					const int line = first + static_cast<int>((mouse[1] - kChoicesY) / kRowHeight);
					return line < Count() ? line : kNothing;
				}
				if (first > 0 && in(kBarX, kTop + kLine, kBarWidth, kChoicesY - kTop - kLine)) {
					return kArrowUp;
				}
				if (first + kRows < Count() && in(kBarX, kChoicesY + kRows * kRowHeight, kBarWidth, kMoreDown + kArrowHeight - kChoicesY - kRows * kRowHeight)) {
					return kArrowDown;
				}
				for (int i = 0; i < static_cast<int>(hints.size()); ++i) {
					const auto& h = hints[i];
					if (h.does && in(h.from, h.top, h.to - h.from, kHookHeight)) {
						return kFirstHint - i;
					}
				}
				return kNothing;
			}

			// it chooses only by moving: resting on a line it leaves the keys alone, and a list that opens under it on the line that is fitted
			void Point()
			{
				const Drawing::Point now{ Number(menuObj, "mouseX"), Number(menuObj, "mouseY") };
				if (std::abs(now[0] - mouse[0]) < 0.5 && std::abs(now[1] - mouse[1]) < 0.5) {
					return;
				}
				mouse = now;
				if (const int line = UnderPointer(); line >= 0) {
					Go(line);
				}
			}

			// true: a click or the wheel, seen to. The mouse's other buttons are keys like any others: the player may have put Activate on one.
			bool OnMouse(const RE::ButtonEvent* a_event, bool a_down, bool a_up)
			{
				if (*a_event->device != RE::INPUT_DEVICE::kMouse) {
					return false;
				}
				using Button = RE::BS_BUTTON_CODE;
				const auto button = static_cast<Button>(a_event->idCode);
				if (button == Button::kWheelUp || button == Button::kWheelDown) {
					if (a_down) {
						Scroll(button == Button::kWheelUp ? -1 : 1);
					}
					return true;
				}
				if (button != Button::kLeftButton) {
					return false;
				}
				if (a_down) {
					Point();
					pressed = UnderPointer();
				} else if (a_up) {  // on letting go, and only where it was pressed
					Point();
					if (const int on = std::exchange(pressed, static_cast<int>(kNothing)); on == UnderPointer()) {
						Click(on);
					}
				}
				return true;
			}

			void Click(int a_on)
			{
				if (a_on >= 0) {
					if (a_on == row) {
						Choose();
					} else {
						Go(a_on);  // a list has opened under the resting pointer: the second click of a double click must not build something in it
					}
				} else if (a_on == kArrowUp || a_on == kArrowDown) {
					Scroll(a_on == kArrowUp ? -1 : 1);
				} else if (a_on <= kFirstHint) {
					switch (hints[kFirstHint - a_on].does) {
					case 'A':
						Choose();
						break;
					case 'C':
						Second();
						break;
					case 'B':
						Back("the button under the list clicked");
						break;
					}
				}
			}

			// what is seen of the list moves by a line; chosen is what is then under the pointer, or what is left in sight
			void Scroll(int a_by)
			{
				const int to = std::clamp(first + a_by, 0, std::max(Count() - kRows, 0));
				if (to == first || Waiting()) {
					return;
				}
				first = to;
				const int under = UnderPointer(), line = under >= 0 ? under : std::clamp(row, first, first + kRows - 1);
				if (line != row) {
					Go(line);
				} else {
					Sound(kSoundMove);
					Refresh();
				}
			}

			// Start and Esc are called "Pause" outside menus, and the game's pause menu handler, first in line, keeps that one
			// to itself even when it opens nothing (build 45: Start did nothing here). One of the game's button sets calls them
			// "Start" instead; it has nothing else in it. Another of the game's menus adds and removes it the same way.
			void KnowStart(bool a_on)
			{
				if (a_on == knowsStart) {
					return;
				}
				if (const auto map = RE::ControlMap::GetSingleton()) {
					constexpr auto set = RE::UserEvents::INPUT_CONTEXT_ID::kPlayBinkMenu;
					if (a_on) {
						map->PushInputContext(set);
					} else {
						map->PopInputContext(set);
					}
					knowsStart = a_on;
				}
			}

			bool Load()
			{
				// CommonLibF4's LoadMovie leaves out the last parameter this version of the game has (keep to 16:9)
				using Load_t = bool (*)(RE::BSScaleformManager*, RE::IMenu&, Scaleform::Ptr<Movie>&, const char*, const char*, Movie::ScaleModeType, float, bool);
				static REL::Relocation<Load_t> load{ RE::ID::BSScaleformManager::LoadMovie };
				const auto                     manager = RE::BSScaleformManager::GetSingleton();
				if (!manager || !load(manager, *this, uiMovie, kMenuName, nullptr, Movie::ScaleModeType::kShowAll, 0.0f, true) || !uiMovie) {
					return false;
				}
				for (const auto path : { "root1.Menu_mc", "root.Menu_mc" }) {
					if (uiMovie->GetVariable(&menuObj, path) && menuObj.IsDisplayObject()) {
						return true;
					}
				}
				Value root;
				if (uiMovie->GetVariable(&root, "root") && root.IsDisplayObject() && Child(root, "Menu_mc", menuObj) && menuObj.IsDisplayObject()) {
					return true;
				}
				REX::WARN("modify screen: its file loaded but Menu_mc isn't in it");
				return false;
			}

			struct Row
			{
				Value       name, value, state;
				std::string called, text, left;  // what they say
			};

			// a line of the fusion core's list
			struct Core
			{
				int  charge{ 0 };  // as shown; 0 = none
				int  count{ 1 };
				bool fitted{ false };  // what the bike has now
			};

			struct Hint
			{
				Value       glyph, label;
				std::string text;
				char        does{ 0 };  // build 243: for a click: its button, A, B or C (X); 0 = not there
				double      from{ 0.0 }, to{ 0.0 }, top{ 0.0 };
			};

			struct NeedRow
			{
				Value       line;
				std::string text;
			};

			struct Button
			{
				const char* pad;  // the letter that draws it in the game's button font: A and B are themselves, C is X
				const char* key;
				std::string does;
				bool        dim{ false };  // it can't be done now
			};

			bool Draw()
			{
				auto& movie = *uiMovie;
				Value panel, title, word, line;
				movie.CreateObject(&panel, "flash.display.Sprite");
				movie.CreateObject(&above, "flash.display.Sprite");
				if (!panel.IsObject() || !above.IsObject() || !Add(menuObj, panel) || !Add(menuObj, above)) {
					return false;
				}
				constexpr auto bold = "$MAIN_Font_Bold";
				bool           ok = AddText(movie, menuObj, title, bold, kTitleSize, kTitleX, kTitleBase, 500.0, "MOTORCYCLE", Align::kCenter);
				ok = AddShape(movie, panel, frame, kWhite, {}) && ok;
				ok = AddText(movie, menuObj, head, bold, kHeadSize, kHeadX, kTop, 400.0, "PARTS") && ok;
				// the same heading once more, a step higher and dimmer, for when one of the parts is open
				ok = AddText(movie, above, word, bold, kHeadSize, kHeadX, kTop - kHeadStep, 400.0, "PARTS") && ok;
				const double from = kHeadX + Number(word, "textWidth") + kHeadGap, y = kTop - kHeadStep;
				ok = AddShape(movie, above, line, kWhite, { Line(kLeft, kHeadLeft, y, 1, true, false), Line(from, kRight, y, 1, false, true) }) && ok;
				above.SetMember("alpha", Value(kAboveAlpha));
				// build 222: and between the two the open part's name, while one of its slots is open; "PARTS" goes a step higher then
				movie.CreateObject(&partHead, "flash.display.Sprite");
				ok = partHead.IsObject() && Add(menuObj, partHead) && AddText(movie, partHead, partHeadText, bold, kHeadSize, kHeadX, kTop - kHeadStep, 400.0, "") && AddShape(movie, partHead, partHeadLines, kWhite, {}) && ok;
				partHead.SetMember("alpha", Value(kAboveAlpha));

				ok = AddShape(movie, menuObj, bar, kWhite, { Box(kBarX, 0.0, kBarWidth, kRowHeight) }) && ok;
				ok = AddShape(movie, menuObj, markLight, kWhite, { Box(kMarkX, 0.0, kMarkSize, kMarkSize) }) && ok;
				ok = AddShape(movie, menuObj, markDark, kBlack, { Box(kMarkX, 0.0, kMarkSize, kMarkSize) }) && ok;
				ok = AddMore(movie, menuObj, moreUp, kMoreUp, true) && ok;
				ok = AddMore(movie, menuObj, moreDown, kMoreDown, false) && ok;
				for (auto& r : rows) {
					ok = AddText(movie, menuObj, r.name, bold, kRowText, kRowX, 0.0, kBarWidth, "") && ok;
					ok = AddText(movie, menuObj, r.value, bold, kValueText, kValueRight, 0.0, kValueWidth, "", Align::kRight) && ok;
					ok = AddText(movie, menuObj, r.state, bold, kValueText, kValueRight, 0.0, kValueWidth, "", Align::kRight) && ok;
				}
				ok = AddText(movie, menuObj, benefit, bold, kNeedSize, kNeedX, kNeedBase, kRight - kNeedX, "") && ok;
				ok = AddText(movie, menuObj, needHead, bold, kNeedSize, kNeedX, kNeedBase, 200.0, "REQUIRES:") && ok;
				ok = AddShape(movie, menuObj, needBoxes, kWhite, {}) && ok;
				needBoxes.SetMember("alpha", Value(kNeedShade));
				for (std::size_t i = 0; i < needs.size(); ++i) {
					const auto at = NeedBox(i);
					ok = AddText(movie, menuObj, needs[i].line, bold, kNeedText, at[0] + kNeedTextIn, Base(at[1] + kNeedBoxHeight * 0.5, kNeedText), kNeedBoxWidth, "") && ok;
				}

				pad = GamepadInUse();
				ok = AddShape(movie, menuObj, hooks, kWhite, {}) && ok;
				for (auto& h : hints) {
					ok = AddText(movie, menuObj, h.glyph, pad ? "$Controller_Buttons" : bold, pad ? kHintGlyph : kHintSize, kLeft, 0.0, 90.0, "") && ok;
					ok = AddText(movie, menuObj, h.label, bold, kHintSize, kLeft, 0.0, 160.0, "") && ok;
				}
				Refresh();
				seen = g_list;
				menuObj.SetMember("visible", Value(seen));

				// the HUD's colour on all of it, and the game's dark panel behind the list
				filterHolder = std::make_unique<RE::BSGFxShaderFXTarget>(menuObj);
				filterHolder->CreateAndSetFiltersToHUD(RE::HUDColorTypes::kGameplayHUDColor, 1.0f);
				shaderFXObjects.push_back(filterHolder.get());
				back = std::make_unique<RE::BSGFxShaderFXTarget>(panel);
				back->EnableShadedBackground(RE::HUDColorTypes::kMenuNoColorBackground, 1.0f);
				shaderFXObjects.push_back(back.get());
				REX::INFO("modify screen: made (title {:.0f} wide, {} shown, drawn {})", Number(title, "textWidth"), pad ? "gamepad buttons" : "keys", ok ? "ok" : "with problems");
				return ok;
			}

			// everything that depends on the open list and the chosen row
			void Refresh()
			{
				counted = g_counted;
				const bool choosing = part >= 0, core = AtCore();
				const auto look = BikeLook::fitted.load();
				if (core) {
					ListCores();
					row = std::min(row, Count() - 1);
				}
				const bool lamp = AtHeadlight(), flame = AtFlame(), bags = AtBags(), fenders = AtFenders();
				const bool stay = !Bags::CanFit(Bags::kNone, g_things);  // build 185: the saddlebags can't come off, something is inside
				const bool slots = AtSlots(), model = AtModels(), misc = AtMisc();        // build 222
				const auto models = BikeLook::models.load();
				const int  count = Count(), lines = kRows;
				first = std::clamp(first, std::max(row - lines + 1, 0), row);

				// the box, with the open list's heading standing on its top line
				headText = !choosing ? "PARTS" : slot == kNoSlot ? Upper(kPartNames[part]) : Upper(kSlotNames[slot]);
				head.SetMember("text", Value(headText.c_str()));
				const double from = kHeadX + Number(head, "textWidth") + kHeadGap;
				bool         costs = choosing && !core && !slots && !(bags && Bags::AllBuilt()) && !(flame && Flame::AllBuilt());  // a core costs nothing, nor do saddlebags and flames that are hers
				for (std::size_t i = 0; !choosing && i < BikeLook::kParts; ++i) {
					costs = costs || !BikeWear::PriceOf(i).empty();  // the same size for the whole list, so it doesn't jump from line to line
				}
				// build 75: room for the line about a pre-war part, for the whole list as for the costs: when a part that wears is
				// open, or in the list of parts when one of them is pre-war
				// (build 222: in a part's slots when its model has such a line, and in the list of its models)
				bool room = model || misc || (slots && (*Benefit(part, models[part]) || Mods::On(part) != Mods::kNone));  // build 226: or it has a mod
				for (std::size_t i = 0; !choosing && i < BikeLook::kParts; ++i) {
					room = room || *Benefit(i, models[i]);
				}
				room = room || (bags && stay && !costs);  // the line that says so; with costs in the list it stands where they do, as none costs nothing
				needDown = room ? kBenefitStep : 0.0;
				const double bottom = (costs ? kBottom : kPartsBottom) + needDown;
				Fill(frame, kWhite, { Line(kLeft, kHeadLeft, kTop, 1, true, false), Line(from, kRight, kTop, 1, false, true), Line(kLeft, kRight, bottom, -1, true, true) });
				above.SetMember("visible", Value(choosing));
				above.SetMember("y", Value(slot == kNoSlot ? 0.0 : -kHeadStep));
				partHead.SetMember("visible", Value(slot != kNoSlot));
				if (slot != kNoSlot) {
					const auto name = Upper(kPartNames[part]);
					partHeadText.SetMember("text", Value(name.c_str()));
					const double after = kHeadX + Number(partHeadText, "textWidth") + kHeadGap, y = kTop - kHeadStep;
					Fill(partHeadLines, kWhite, { Line(kLeft, kHeadLeft, y, 1, true, false), Line(after, kRight, y, 1, false, true) });
				}

				const double start = kChoicesY;
				bool         marked = false;
				for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
					auto&      r = rows[i];
					const int  n = first + i;
					const bool there = i < lines && n < count, chosen = n == row;
					r.name.SetMember("visible", Value(there));
					r.value.SetMember("visible", Value(there));
					r.state.SetMember("visible", Value(there));
					if (!there) {
						continue;
					}
					r.left.clear();
					r.text.clear();  // build 227: or the list before stands here still, where a list has nothing of its own to say (Fenders, Misc)
					bool fitted = false, dim = false;
					if (core) {
						const auto& c = cores[n];
						r.called = !c.charge ? "None" : c.count > 1 ? std::format("{} ({})", kPartNames[part], c.count) : kPartNames[part];
						r.text = c.charge ? std::format("{} %", c.charge) : "";
						fitted = c.fitted;
					} else if (lamp) {
						r.called = Headlight::kKinds[n].name;
						r.text.clear();
						fitted = static_cast<std::size_t>(n) == Headlight::fitted;
						dim = !Buildable(static_cast<std::size_t>(n));
					} else if (flame) {
						r.called = Flame::kKinds[n].name;
						r.text.clear();
						fitted = static_cast<std::size_t>(n) == Flame::fitted;
						dim = !Affordable(Flame::PriceOf(static_cast<std::size_t>(n)));
					} else if (bags) {
						const auto kind = static_cast<std::size_t>(n);
						r.called = Bags::kPairs[n].name;
						fitted = kind == Bags::fitted;
						r.text = fitted && kind != Bags::kNone ? Saddlebags::OfAll(g_weight) : "";
						dim = kind == Bags::kNone ? stay : !Affordable(Bags::PriceOf(kind));
					} else if (fenders) {  // build 224
						const auto kind = Fenders::At(n);
						r.called = Fenders::kNames[kind];
						fitted = kind == Fenders::fitted;
						dim = !Fenders::CanFit(kind);
					} else if (slots) {  // build 222: what is in each slot
						r.called = n == kModelSlot ? std::format("Model {}", BikeLook::kModelNames[models[part]]) : kSlotNames[n];  // build 229: letter and name, as in the list it opens
						r.text = n == kModelSlot ? BikeLook::kModelTitles[models[part]] : n == kMiscSlot ? Mods::kKinds[Mods::On(part)].name : Describe(part, look[part]);
					} else if (model) {  // each one that is hers with its own condition
						r.called = std::format("Model {}", BikeLook::kModelNames[n]);
						r.text = BikeLook::kModelTitles[n];  // build 229, in the columns of the list of parts
						r.left = BikeLook::Owned(part, n) ? std::format("{} %", BikeWear::ShownOf(BikeWear::lost[part][n])) : "";
						fitted = n == models[part];
						dim = !ModelObtainable(part, n);
					} else if (misc) {  // build 226
						const auto mod = Mods::At(part, n);
						r.called = Mods::kKinds[mod].name;
						fitted = mod == Mods::On(part);
						dim = !ModObtainable(mod);
					} else if (choosing) {
						const auto  number = FinishAt(n);
						const auto& finish = BikeLook::FinishesOf(part)[number];
						r.called = finish.name;
						r.text = chosen && finish.shine[shine] ? finish.shine[shine] : "";
						fitted = number == look[part].finish;
						dim = !Obtainable(part, number);  // dim like the station's: not enough to build it
					} else {
						r.called = kPartNames[n];
						if (n < BikeLook::kParts) {
							r.text = BikeLook::HasModels(n) ? std::format("Model {}", BikeLook::kModelNames[models[n]]) : Describe(n, look[n]);
							r.left = BikeWear::Wears(n) ? std::format("{} %", BikeWear::Shown(n)) : "";
						} else if (n == kHeadlightLine) {
							r.text = Headlight::kKinds[Headlight::Lit()].name;
						} else if (n == kFlameLine) {
							r.text = Flame::kKinds[Flame::fitted].name;
						} else if (n == kFendersLine) {
							r.text = Fenders::kNames[Fenders::fitted];
						} else if (n == kBagsLine) {
							r.text.clear();
							r.left = Bags::fitted == Bags::kNone ? "None" : Saddlebags::OfAll(g_weight);
						} else {
							const float charge = g_core;
							r.text.clear();
							r.left = charge < 0.0f ? "None" : std::format("{} %", ShownCharge(charge));
						}
					}
					const double middle = start + (i + 0.5) * kRowHeight;
					Say(r.name, r.called.c_str(), kRowText, middle, chosen, dim);
					r.value.SetMember("x", Value((choosing && !model ? kValueRight : kFinishRight) - kValueWidth + kGutter));
					Say(r.value, r.text.c_str(), kValueText, middle, chosen, dim);
					Say(r.state, r.left.c_str(), kValueText, middle, chosen, dim);
					if (chosen) {
						bar.SetMember("y", Value(middle - kRowHeight * 0.5));
					}
					if (fitted) {
						marked = true;
						markLight.SetMember("visible", Value(!chosen));
						markDark.SetMember("visible", Value(chosen));
						(chosen ? markDark : markLight).SetMember("y", Value(middle - kMarkSize * 0.5));
					}
				}
				if (!marked) {
					markLight.SetMember("visible", Value(false));
					markDark.SetMember("visible", Value(false));
				}
				moreUp.SetMember("visible", Value(first > 0));
				moreDown.SetMember("visible", Value(first + lines < count));

				const auto repair = choosing ? std::vector<BikeLook::Need>{} : BikeWear::PriceOf(row);
				const auto sel = static_cast<std::size_t>(row);
				const auto price = lamp              ? Headlight::PriceOf(sel) :
				                   flame             ? Flame::PriceOf(sel) :
				                   bags              ? Bags::PriceOf(sel) :
				                   model             ? BikeLook::ModelPrice(part, sel) :
				                   misc              ? Mods::PriceOf(Mods::At(part, sel)) :
				                   AtFinishes()      ? BikeLook::PriceOf(part, FinishAt(row)) :
				                                       std::span<const BikeLook::Need>{ repair };
				const bool        bare = AtFinishes() && BikeLook::NeedsPreWar(part, FinishAt(row));  // build 148
				std::vector<Also> also;  // what it needs beside components
				if (lamp && !price.empty() && Headlight::NeedsScience(sel)) {
					also.push_back({ g_perkNames[Perks::kScience1], Perks::Has(Perks::kScience1) });
				} else if (fenders && Fenders::TakesOff(Fenders::At(static_cast<int>(sel)))) {
					also.push_back({ g_perkNames[Fenders::kPerk], Perks::Has(Fenders::kPerk) });
				} else if (bare) {
					also.push_back({ part == BikeLook::kTrim ? "Pre-War Part 0/1" : "Model B or better", false });
				} else if (misc && !price.empty()) {
					const auto perk = Mods::kKinds[Mods::At(part, sel)].perk;
					also.push_back({ g_perkNames[perk], Perks::Has(perk) });
				} else if (model && !price.empty()) {
					for (const auto perk : BikeLook::ModelPerks(sel)) {
						also.push_back({ g_perkNames[perk], Perks::Has(perk) });
					}
				}
				ShowNeeds(price, also);
				const std::size_t of = choosing ? part : row, is = model ? sel : of < BikeLook::kParts ? models[of] : 0;
				const auto& mod = Mods::kKinds[misc ? Mods::At(part, sel) : slots && row == kMiscSlot ? Mods::On(part) : Mods::kNone];
				const bool  mods = misc || (slots && row == kMiscSlot);
				ShowBenefit(mods ? mod.does : core || lamp || flame || fenders || AtFinishes() ? "" : bags ? (stay && sel == Bags::kNone ? "Empty them first" : "") : Benefit(of, is), mods ? mod.doesShort : Benefit(of, is, true));
				if (!choosing) {
					ShowHints(bottom, { { "A", "ENTER)", "CHOOSE" }, { "C", "R)", repair.empty() ? "" : "REPAIR", !Affordable(price) }, { "B", "TAB)", "DONE" } });
				} else if (core) {
					const auto& c = cores[row];
					ShowHints(bottom, { { "A", "ENTER)", c.fitted ? "" : !c.charge ? "TAKE OUT" : cores[0].fitted ? "PUT IN" : "SWAP" }, { "B", "TAB)", "BACK" } });
				} else if (slots) {
					ShowHints(bottom, { { "A", "ENTER)", "CHOOSE" }, { "B", "TAB)", "BACK" } });
				} else if (misc) {
					const auto at = Mods::At(part, sel);
					ShowHints(bottom, { { "A", "ENTER)", at == Mods::On(part) ? "" : at == Mods::kNone ? "TAKE OFF" : price.empty() ? "FIT" : "BUILD", !ModObtainable(at) }, { "B", "TAB)", "BACK" } });
				} else if (model) {
					ShowHints(bottom, { { "A", "ENTER)", price.empty() ? "FIT" : "BUILD", !ModelObtainable(part, sel) }, { "B", "TAB)", "BACK" } });
				} else if (lamp) {
					ShowHints(bottom, { { "A", "ENTER)", price.empty() ? "FIT" : "BUILD", !Buildable(sel) }, { "B", "TAB)", "BACK" } });
				} else if (flame) {
					ShowHints(bottom, { { "A", "ENTER)", price.empty() ? "FIT" : "BUILD", !Affordable(price) }, { "B", "TAB)", "BACK" } });
				} else if (fenders) {
					ShowHints(bottom, { { "A", "ENTER)", Fenders::At(static_cast<int>(sel)) == Fenders::fitted ? "" : Fenders::TakesOff(Fenders::At(static_cast<int>(sel))) ? "TAKE OFF" : "FIT", !Fenders::CanFit(Fenders::At(static_cast<int>(sel))) }, { "B", "TAB)", "BACK" } });
				} else if (bags) {
					ShowHints(bottom, { { "A", "ENTER)", sel == Bags::fitted ? "" : sel == Bags::kNone ? "TAKE OFF" : price.empty() ? "FIT" : "BUILD", sel == Bags::kNone ? stay : !Affordable(price) }, { "B", "TAB)", "BACK" } });
				} else {
					const auto other = BikeLook::FinishesOf(part)[FinishAt(row)].shine[1 - shine];
					ShowHints(bottom, { { "A", "ENTER)", price.empty() ? "FIT" : "BUILD", bare || !Affordable(price) }, { "C", "R)", other ? Upper(other) : "" }, { "B", "TAB)", "BACK" } });
				}
			}

			// a text of the list on the row around a_middle; dark on the chosen one
			static void Say(Value& a_text, const char* a_string, double a_size, double a_middle, bool a_chosen, bool a_dim)
			{
				a_text.SetMember("alpha", Value(a_dim ? kDim : 1.0));
				a_text.SetMember("text", Value(a_string));
				a_text.SetMember("textColor", Value(a_chosen ? kBlack : kWhite));
				a_text.SetMember("y", Value(Base(a_middle, a_size) - kGutter - kAscent * a_size));
			}

			// build 75: the line about a pre-war part (build 185: or why the saddlebags don't come off); the short words if the long ones don't fit in the box
			void ShowBenefit(const char* a_text, const char* a_short)
			{
				benefit.SetMember("visible", Value(*a_text != 0));
				if (!*a_text) {
					return;
				}
				benefit.SetMember("text", Value(a_text));
				constexpr double room = kRight - kNeedX - 2.0 * kGutter - 4.0;
				const double     width = Number(benefit, "textWidth");
				const bool       fits = width <= room;
				if (!fits) {
					benefit.SetMember("text", Value(a_short));
				}
				if (measured.size() < 4 && measured.insert(a_text).second) {
					REX::INFO("modify screen: the line \"{}\" is {:.0f} wide, {:.0f} fit{}", a_text, width, room, fits ? "" : std::format("; the short one instead, {:.0f} wide", Number(benefit, "textWidth")));
				}
			}

			// under the list: what the chosen finish or the repair of the chosen part costs, as "what she has / what it takes"; nothing if it's free.
			// Build 76: and a_also, what else it needs, after them, dim if she hasn't got it: the perk for a headlight type, "Science! 1";
			// build 148: the pre-war part that plating goes over; build 222: the perks for a model.
			struct Also
			{
				std::string text;
				bool        got{ false };
			};
			void ShowNeeds(std::span<const BikeLook::Need> a_price, std::span<const Also> a_also)
			{
				const std::size_t shown = a_price.size() + a_also.size();
				needHead.SetMember("visible", Value(shown > 0));
				needHead.SetMember("y", Value(kNeedBase + needDown - kGutter - kAscent * kNeedSize));
				std::vector<Outline> boxes;
				for (std::size_t i = 0; i < needs.size(); ++i) {
					auto&      n = needs[i];
					const bool there = i < shown;
					n.line.SetMember("visible", Value(there));
					if (there) {
						const bool also = i >= a_price.size();
						const int  have = also ? 0 : g_have[a_price[i].what].load();
						n.text = also ? a_also[i - a_price.size()].text : std::format("{} {}/{}", g_names[a_price[i].what], have, a_price[i].count);
						n.line.SetMember("text", Value(n.text.c_str()));
						n.line.SetMember("alpha", Value((also ? !a_also[i - a_price.size()].got : have < a_price[i].count) ? kDim : 1.0));
						const auto at = NeedBox(i, needDown);
						n.line.SetMember("y", Value(Base(at[1] + kNeedBoxHeight * 0.5, kNeedText) - kGutter - kAscent * kNeedText));
						boxes.push_back(Box(at[0], at[1], kNeedBoxWidth, kNeedBoxHeight));
					}
				}
				Fill(needBoxes, kWhite, boxes);
			}

			// the buttons under the window's lower edge, side by side from its left edge on; one without a text is left out
			void ShowHints(double a_bottom, std::initializer_list<Button> a_buttons)
			{
				std::size_t used = 0;
				for (const auto& b : a_buttons) {
					if (b.does.empty() || used == hints.size()) {
						continue;
					}
					auto& h = hints[used++];
					h.text = b.does;
					h.does = *b.pad;
					h.glyph.SetMember("text", Value(pad ? b.pad : b.key));
					h.label.SetMember("text", Value(h.text.c_str()));
					h.glyph.SetMember("alpha", Value(b.dim ? kDim : 1.0));
					h.label.SetMember("alpha", Value(b.dim ? kDim : 1.0));
				}
				double       x = kLeft + kHookSpace, right = kLeft;
				const double base = a_bottom + kHintDown - kGutter;
				for (std::size_t i = 0; i < hints.size(); ++i) {
					auto& h = hints[i];
					h.glyph.SetMember("visible", Value(i < used));
					h.label.SetMember("visible", Value(i < used));
					if (i >= used) {
						h.does = 0;
					} else {
						h.from = x;
						h.top = a_bottom + kHookDown;
						h.glyph.SetMember("x", Value(x - kGutter));
						h.glyph.SetMember("y", Value(base - kAscent * (pad ? kHintGlyph : kHintSize)));
						x += Number(h.glyph, "textWidth") + kHintGap;
						h.label.SetMember("x", Value(x - kGutter));
						h.label.SetMember("y", Value(base - kAscent * kHintSize));
						x += Number(h.label, "textWidth");
						h.to = x;
						right = x + kHookSpace;
						x += kHintSpace;
					}
				}
				Fill(hooks, kWhite, { Hook(kLeft, a_bottom + kHookDown, 1), Hook(right, a_bottom + kHookDown, -1) });
			}

			// something is being built: the main thread does that in the next frame
			static bool Waiting() { return g_order.load().state == Order::kAsked; }

			bool AtCore() const { return part == kCoreLine; }
			bool AtHeadlight() const { return part == kHeadlightLine; }
			bool AtFlame() const { return part == kFlameLine; }
			bool AtBags() const { return part == kBagsLine; }
			bool AtFenders() const { return part == kFendersLine; }
			// build 222: a part that wears opens its slots, one of these its list; the trim has only its finishes
			bool HasSlots() const { return part >= 0 && BikeLook::HasModels(part); }
			bool AtSlots() const { return HasSlots() && slot == kNoSlot; }
			bool AtModels() const { return HasSlots() && slot == kModelSlot; }
			bool AtMisc() const { return HasSlots() && slot == kMiscSlot; }
			bool AtFinishes() const { return part == BikeLook::kTrim || (HasSlots() && slot == kFinishSlot); }

			int Count() const
			{
				return static_cast<int>(part < 0 ? kPartNames.size() : AtCore() ? cores.size() : AtHeadlight() ? Headlight::kTypes : AtFlame() ? Flame::kColors : AtBags() ? Bags::kKinds : AtFenders() ? static_cast<std::size_t>(Fenders::kKinds) : AtSlots() ? static_cast<std::size_t>(Mods::CountFor(part) ? kSlots : kMiscSlot) : AtMisc() ? 1 + Mods::CountFor(part) : AtModels() ? static_cast<std::size_t>(BikeLook::kModels) : BikeLook::OfferedOn(part).size());
			}

			// build 135: the finish on a line of the open part's list; not its line's number any more, as some are taken out
			std::size_t FinishAt(int a_row) const { return BikeLook::OfferedOn(part)[a_row]; }

			// none, the one in the bike, then those she carries
			void ListCores()
			{
				const float charge = g_core;
				cores.assign(1, Core{ 0, 1, charge < 0.0f });
				if (charge >= 0.0f) {
					cores.push_back({ ShownCharge(charge), 1, true });
				}
				if (const auto carried = g_carried.load()) {
					for (const auto& c : *carried) {
						cores.push_back({ c.charge, c.count, false });
					}
				}
			}

			// what the open part would have on it with the chosen row
			BikeLook::Fit Chosen() const
			{
				const bool shines = BikeLook::FinishesOf(part)[FinishAt(row)].shine[0] != nullptr;
				return { static_cast<std::uint8_t>(FinishAt(row)), static_cast<std::uint8_t>(shines ? shine : 0) };
			}

			// puts the chosen finish on the bike to look at
			void Try()
			{
				auto look = BikeLook::fitted.load();
				look[part] = Chosen();
				BikeLook::shown = look;
			}

			// build 222: a model has no look of its own, but a broken one looks wrecked
			void TryModel()
			{
				auto now = BikeLook::models.load();
				now[part] = static_cast<std::uint8_t>(row);
				BikeLook::shownModels = now;
			}

			void Move(int a_by) { Go(std::clamp(row + a_by, 0, Count() - 1)); }

			void Go(int to)
			{
				if (to != row && !Waiting()) {
					Sound(kSoundMove);
					row = to;
					if (AtFinishes()) {
						Try();
					} else if (AtModels()) {
						TryModel();  // the headlight's types aren't shown on the bike: it is only lit while she rides; the flame's colours: FlameLookedAt
					} else if (AtFenders()) {
						Fenders::shown = Fenders::At(row);
					} else if (AtBags()) {
						Bags::shown = static_cast<std::size_t>(row);
					}
					Refresh();
				}
			}

			void Choose()
			{
				if (!g_bike || Waiting()) {
					return;  // the screen is about to close, or busy
				}
				if (part < 0) {
					Sound(kSoundOK);
					part = row;
					slot = kNoSlot;
					if (AtSlots()) {
						row = 0;
						shine = 0;
					} else if (AtCore()) {
						row = g_core < 0.0f ? 0 : 1;  // what is in the bike
					} else if (AtHeadlight()) {
						row = static_cast<int>(Headlight::Lit());
						shine = 0;
					} else if (AtFlame()) {
						row = static_cast<int>(Flame::fitted.load());
						shine = 0;
					} else if (AtFenders()) {
						row = Fenders::LineOf(Fenders::fitted);
						shine = 0;
					} else if (AtBags()) {
						row = static_cast<int>(Bags::fitted.load());
						shine = 0;
					} else {
						const auto fit = BikeLook::fitted.load()[part];
						row = BikeLook::RowOf(part, fit.finish);
						shine = fit.shine;
					}
					first = 0;
					held = 0;
					Refresh();
				} else if (AtSlots()) {  // build 222
					Sound(kSoundOK);
					slot = row;
					const auto fit = BikeLook::fitted.load()[part];
					row = AtModels() ? BikeLook::models.load()[part] : AtMisc() ? static_cast<int>(Mods::RowOf(part, Mods::On(part))) : BikeLook::RowOf(part, fit.finish);
					shine = fit.shine;
					first = 0;
					held = 0;
					Refresh();
				} else if (AtMisc()) {  // build 226
					const auto mod = Mods::At(part, row);
					if (mod == Mods::On(part)) {
						return;
					}
					const bool can = ModObtainable(mod);
					Sound(can ? kSoundOK : kSoundBack);
					if (!can) {
						return;
					}
					if (!Mods::Hers(mod)) {
						g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), { mod, 0 }, 0, Order::kMisc };
						return;
					}
					REX::INFO("modify screen: {} fitted: Misc {}, instead of {}", kPartNames[part], Mods::kKinds[mod].name, Mods::kKinds[Mods::On(part)].name);
					Mods::Fit(part, mod);
					Leave();
				} else if (AtModels()) {
					const bool can = ModelObtainable(part, row);
					Sound(can ? kSoundOK : kSoundBack);
					if (!can) {
						return;
					}
					if (!BikeLook::Owned(part, row)) {
						g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), { static_cast<std::uint8_t>(row), 0 }, 0, Order::kModel };
						return;
					}
					if (const auto was = BikeLook::models.load()[part]; was != row) {
						BikeLook::FitModel(part, static_cast<std::uint8_t>(row));
						BikeWear::Renew(part);
						REX::INFO("modify screen: {} fitted: Model {} at {} %, instead of {}", kPartNames[part], BikeLook::kModelNames[row], BikeWear::Shown(part), BikeLook::kModelNames[was]);
					}
					Leave();
				} else if (AtCore()) {
					if (!cores[row].fitted) {
						Sound(kSoundOK);
						g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), {}, static_cast<std::int16_t>(cores[row].charge) };
					}
				} else if (AtHeadlight()) {
					const auto type = static_cast<std::size_t>(row);
					const auto price = Headlight::PriceOf(type);
					const bool can = Buildable(type);
					Sound(can ? kSoundOK : kSoundBack);
					if (!price.empty()) {
						if (can) {
							g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), { static_cast<std::uint8_t>(type), 0 } };
						}
						return;
					}
					Headlight::fitted = type;
					REX::INFO("modify screen: headlight fitted: {}", Headlight::kKinds[type].name);
					Leave();
				} else if (AtFlame()) {  // build 192
					const auto color = static_cast<std::size_t>(row);
					const auto price = Flame::PriceOf(color);
					const bool can = Affordable(price);
					Sound(can ? kSoundOK : kSoundBack);
					if (!price.empty()) {
						if (can) {
							g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), { static_cast<std::uint8_t>(color), 0 } };
						}
						return;
					}
					Flame::Fit(color);
					REX::INFO("modify screen: flame color fitted: {}", Flame::kKinds[color].name);
					Leave();
				} else if (AtFenders()) {  // build 224: nothing to pay
					const auto kind = Fenders::At(row);
					if (kind != Fenders::fitted) {
						const bool can = Fenders::CanFit(kind);
						Sound(can ? kSoundOK : kSoundBack);
						if (can) {
							Fenders::Fit(kind);
							REX::INFO("modify screen: fenders fitted: {}", Fenders::kNames[kind]);
							Leave();
						}
					}
				} else if (AtBags()) {
					const auto kind = static_cast<std::size_t>(row);
					if (kind != Bags::fitted) {  // all of it on the main thread: paying, and whether they are empty when they come off
						const bool can = Bags::CanFit(kind, g_things) && Affordable(Bags::PriceOf(kind));
						Sound(can ? kSoundOK : kSoundBack);
						if (can) {
							g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), { static_cast<std::uint8_t>(kind), 0 } };
						}
					}
				} else {
					const auto price = BikeLook::PriceOf(part, FinishAt(row));
					const bool can = Obtainable(part, FinishAt(row));
					Sound(can ? kSoundOK : kSoundBack);
					if (!price.empty()) {
						if (can) {
							g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(part), Chosen() };
						}
						return;
					}
					auto look = BikeLook::fitted.load();
					look[part] = Chosen();
					BikeLook::fitted = look;
					REX::INFO("modify screen: {} fitted: {}", kPartNames[part], Describe(part, look[part]));
					Leave();
				}
			}

			// X and R
			void Second()
			{
				if (part < 0) {
					Repair();
				} else {
					SwitchShine();
				}
			}

			// B and Tab
			void Back(const char* a_why)
			{
				if (part >= 0 && g_list) {
					if (!Waiting()) {
						Sound(kSoundBack);
					}
					Leave();
				} else {
					AskToClose(a_why);
				}
			}

			// the chosen line of the list of parts
			void Repair()
			{
				if (!g_bike || Waiting()) {
					return;
				}
				const auto price = BikeWear::PriceOf(row);
				if (price.empty()) {
					return;
				}
				if (Affordable(price)) {
					g_order = Order{ Order::kAsked, static_cast<std::uint8_t>(row), {}, 0, Order::kRepair };  // heard when it's done
				} else {
					Sound(kSoundBack);
				}
			}

			void SwitchShine()
			{
				if (AtFinishes() && !Waiting() && BikeLook::FinishesOf(part)[FinishAt(row)].shine[0]) {
					Sound(kSoundSwitch);
					shine = 1 - shine;
					Try();
					Refresh();
				}
			}

			// a choice that was only being looked at comes off the bike again
			static void ShowFitted()
			{
				BikeLook::shown = BikeLook::fitted.load();
				BikeLook::shownModels = BikeLook::models.load();
				Bags::shown = Bags::fitted.load();
				Fenders::shown = Fenders::fitted.load();
			}

			// back to the list of parts, or (build 222) from one of a part's slots to its slots; what was only being looked at comes off again
			void Leave()
			{
				if (Waiting()) {
					return;
				}
				ShowFitted();
				if (slot != kNoSlot) {
					row = slot;
					slot = kNoSlot;
				} else {
					row = part;
					part = -1;
				}
				first = 0;
				held = 0;
				Refresh();
			}

			// the list goes at once, she gets up, then the screen closes; a choice that was only being looked at comes off again
			void AskToClose(const char* a_why)
			{
				if (!g_leaving.exchange(true)) {
					ShowFitted();
					if (seen) {
						Sound(kSoundClose);
					}
					g_list = false;
					held = 0;
					REX::INFO("modify screen: {}, the list closes", a_why);
				}
			}

			void Hold(int a_direction)
			{
				held = a_direction;
				wait = 0.4f;
				Move(a_direction);
			}

			std::unique_ptr<RE::BSGFxShaderFXTarget> back;
			std::array<Row, kRows>                   rows;
			std::array<Hint, 3>                      hints;
			std::array<NeedRow, 6>                   needs;  // as many as fit under the list, three lines of two
			static_assert(BikeLook::kMostNeeds <= 6);
			Value                                    partHead, partHeadText, partHeadLines;  // build 222: the open part's name over its open slot's
			Value                                    frame, head, above, bar, markLight, markDark, moreUp, moreDown, needHead, needBoxes, hooks;
			Value                                    benefit;           // build 75: the line about a pre-war part
			double                                   needDown{ 0.0 };   // how far the costs stand lower for it
			std::set<std::string>                    measured;          // pre-war lines already in the log
			std::uint32_t                            counted{ 0 };  // g_counted when the screen was last drawn
			std::string                              headText;
			std::vector<Core>                        cores;       // the fusion core's list as it was last drawn
			int                                      part{ -1 };  // the line of the list of parts that is open: a part's finishes, the headlight's types, the saddlebags' kinds or the cores; -1 = the list of parts
			int                                      slot{ kNoSlot };  // build 222: the one of that part's slots that is open
			int                                      row{ 0 };    // the chosen row of the open list
			int                                      first{ 0 };  // the row at the top of what is visible of it
			int                                      shine{ 0 };  // the shine level while choosing
			int                                      held{ 0 };   // -1 up, 1 down
			float                                    wait{ 0.0f };  // until a held direction moves again, s
			RE::DIRECTION_VAL                        stick{ RE::DIRECTION_VAL::kNone };
			bool                                     pad{ false };  // gamepad buttons shown, not keys
			bool                                     pointer{ false };  // build 243: the mouse's pointer is shown
			Drawing::Point                           mouse{ 0.0, 0.0 };  // where it was last seen, in the stage's numbers
			int                                      pressed{ kNothing };  // what it was on as the button went down
			bool                                     closeDown{ false };
			bool                                     seen{ false };  // the list is shown
			bool                                     knowsStart{ false };
			bool                                     ready{ false };
		};

		RE::IMenu* Create(const RE::UIMessage&)
		{
			return new Screen;
		}
	}

	void Register(const CoreWork& a_cores)
	{
		if (g_registered) {
			return;
		}
		g_cores = a_cores;
		if (const auto ui = RE::UI::GetSingleton()) {
			ui->RegisterMenu(kMenuName, Create);
			g_registered = true;
			REX::INFO("modify screen: registered with the game's menus");
		} else {
			REX::ERROR("modify screen: the game's menu system isn't there; no Modify button");
		}
	}

	bool Update(const RE::ObjectRefHandle& a_bike, float a_core)
	{
		if (!g_registered) {
			return false;
		}
		JoinPrompt();
		g_bike = a_bike;
		g_core = a_core;
		Serve();
		if (g_open && !g_leaving) {
			g_work.Update();
		} else {
			g_work.Stop();
		}
		if (g_open) {
			// she may get or lose junk and cores while the screen is open (the game goes on)
			static int wait = 0;
			if (--wait <= 0) {
				wait = 30;
				CountJunk(false);
				CountCores();
				CountBags();
			}
		}
		if (g_open && !a_bike) {
			Close("the bike can't be modified any more");
		}
		if (g_open && g_leaving) {
			// Driver.cpp closes the screen when she's up (about 5 s). Whatever goes wrong there, the player isn't left in here.
			const double now = Platform::NowSeconds();
			if (g_leftAt == 0.0) {
				g_leftAt = now;
			} else if (now - g_leftAt > 10.0) {
				g_leftAt = now;
				g_closing = false;
				Close("the list was closed 10 s ago");
			}
		}
		return g_open;
	}

	void ShowList()
	{
		if (g_open && !g_leaving && !g_noList) {
			g_list = true;
		}
	}

	bool OpenForWork()
	{
		if (!g_registered || g_open || g_failed) {
			return false;
		}
		g_noList = true;
		g_list = false;
		g_leaving = false;
		g_leftAt = 0.0;
		g_closing = false;
		Show(true);
		return true;
	}

	void PlayWork(std::span<const BikeLook::Need> a_parts)
	{
		if (g_open && !g_leaving) {
			g_work.Start(a_parts);
		}
	}

	int LookedAt() { return g_open && g_list && !g_leaving ? g_line.load() : -1; }

	bool PointerShown() { return g_open && g_list && !g_leaving && g_pointer; }

	int FlameLookedAt() { return g_open && g_list && !g_leaving ? g_flame.load() : -1; }

	bool Leaving() { return g_leaving; }

	void Close(const char* a_why)
	{
		g_work.Stop();
		if (g_open && !g_closing.exchange(true)) {
			REX::INFO("modify screen: closing ({})", a_why);
			Show(false);
		} else if (!g_open) {
			g_noList = false;  // build 129: it never opened
		}
	}
}
