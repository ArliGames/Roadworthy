#pragma once

#include "Perks.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>

// Build 47: what can be put on each part of the bike. One table for the Modify screen (names), Driver.cpp (material files)
// and the co-save (numbers). Build 48: and what it costs.
namespace BikeLook
{
	// The numbers of the parts, the finishes and the two shine levels are written to the co-save: only ever add at the end.
	//
	// The trim is the bare metal on the panels (grille, fins, lettering, tank cap plate, exhaust tip, front lamp).
	enum Part : std::size_t { kPanels, kTrim, kEngine, kFrame, kFork, kWheels, kParts };

	struct Finish
	{
		const char*                name;
		std::array<const char*, 2> shine;  // the names of its two levels, or nothing if it has none
		std::array<const char*, 2> file;   // the material file of each level, made by tools\paint\7_materials.py
		std::array<const char*, 2> worn;   // the same weathered (build 137), made by tools\paint\13_weathered_materials.py; old is old either way
		// build 150: a paint with lettering: the material files of the thin pieces on tank and tail that carry it, for each level, clean and weathered
		// (tools\paint\themes). Nothing for every other finish: the pieces stay hidden.
		std::array<const char*, 2> lettering{};
		std::array<const char*, 2> letteringWorn{};
	};

	inline constexpr const char* kOldFile = "Materials\\Vehicles\\Motorcycle\\Motorcycle_Dirty.BGSM";
	inline constexpr const char* kWreckFile = "Materials\\Roadworthy\\MC_Wreck.BGSM";  // any broken part (build 70), made by tools\paint\8b_wrecked_files.py

	// (build 222: the old look is called Original; it may be a strong part's too)
	inline constexpr Finish kPanelFinishes[]{
		{ "Original", {}, { kOldFile, kOldFile }, { kOldFile, kOldFile } },
		{ "Red", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Red.BGSM", "Materials\\Roadworthy\\MC_Paint_Red.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Red.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Red.BGSM" } },
		{ "Mustard", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Orange.BGSM", "Materials\\Roadworthy\\MC_Paint_Orange.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Orange.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Orange.BGSM" } },  // taken out in build 149, see Instead
		{ "Green", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Green.BGSM", "Materials\\Roadworthy\\MC_Paint_Green.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Green.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Green.BGSM" } },
		{ "Teal", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Teal.BGSM", "Materials\\Roadworthy\\MC_Paint_Teal.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Teal.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Teal.BGSM" } },
		{ "Midnight Blue", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_MidnightBlue.BGSM", "Materials\\Roadworthy\\MC_Paint_MidnightBlue.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_MidnightBlue.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_MidnightBlue.BGSM" } },
		{ "Plum", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_MidnightBlue.BGSM", "Materials\\Roadworthy\\MC_Paint_MidnightBlue.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_MidnightBlue.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_MidnightBlue.BGSM" } },  // taken out in build 149, see Instead
		{ "Cream", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_White.BGSM", "Materials\\Roadworthy\\MC_Paint_White.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_White.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_White.BGSM" } },  // taken out in build 149, see Instead
		{ "Olive", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Green.BGSM", "Materials\\Roadworthy\\MC_Paint_Green.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Green.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Green.BGSM" } },  // taken out in build 135: not offered any more, see Instead
		{ "Black", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Charcoal.BGSM", "Materials\\Roadworthy\\MC_Paint_Charcoal.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Charcoal.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Charcoal.BGSM" } },
		// bare metal: mirrors the game's chrome picture, or the bike's own street picture
		{ "Silver", { "Mirror", "Soft" }, { "Materials\\Roadworthy\\MC_Silver_Chrome.BGSM", "Materials\\Roadworthy\\MC_Silver_Street.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Silver_Chrome.BGSM", "Materials\\Roadworthy\\MC_Worn_Silver_Street.BGSM" } },
		// build 148
		{ "White", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_White.BGSM", "Materials\\Roadworthy\\MC_Paint_White.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_White.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_White.BGSM" } },
		{ "Orange", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Orange.BGSM", "Materials\\Roadworthy\\MC_Paint_Orange.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Orange.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Orange.BGSM" } },
		{ "Sky Blue", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_SkyBlue.BGSM", "Materials\\Roadworthy\\MC_Paint_SkyBlue.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_SkyBlue.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_SkyBlue.BGSM" } },
		{ "Pink", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Pink.BGSM", "Materials\\Roadworthy\\MC_Paint_Pink.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Pink.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Pink.BGSM" } },
		{ "Gold", { "Mirror", "Soft" }, { "Materials\\Roadworthy\\MC_Gold_Mirror.BGSM", "Materials\\Roadworthy\\MC_Gold_Soft.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Gold_Mirror.BGSM", "Materials\\Roadworthy\\MC_Worn_Gold_Soft.BGSM" } },
		{ "Black Chrome", { "Mirror", "Soft" }, { "Materials\\Roadworthy\\MC_BlackChrome_Mirror.BGSM", "Materials\\Roadworthy\\MC_BlackChrome_Soft.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_BlackChrome_Mirror.BGSM", "Materials\\Roadworthy\\MC_Worn_BlackChrome_Soft.BGSM" } },
		// build 150: the first paint with its own picture and lettering
		{ "Nuka-Cola", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_NukaCola.BGSM", "Materials\\Roadworthy\\MC_Paint_NukaCola.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_NukaCola.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_NukaCola.BGSM" },
			{ "Materials\\Roadworthy\\MC_Decal_Waxed_NukaCola.BGSM", "Materials\\Roadworthy\\MC_Decal_Paint_NukaCola.BGSM" }, { "Materials\\Roadworthy\\MC_WornDecal_Waxed_NukaCola.BGSM", "Materials\\Roadworthy\\MC_WornDecal_Paint_NukaCola.BGSM" } },
		// build 151
		{ "Sunset Sarsaparilla", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_Sunset.BGSM", "Materials\\Roadworthy\\MC_Paint_Sunset.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_Sunset.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_Sunset.BGSM" },
			{ "Materials\\Roadworthy\\MC_Decal_Waxed_Sunset.BGSM", "Materials\\Roadworthy\\MC_Decal_Paint_Sunset.BGSM" }, { "Materials\\Roadworthy\\MC_WornDecal_Waxed_Sunset.BGSM", "Materials\\Roadworthy\\MC_WornDecal_Paint_Sunset.BGSM" } },
		{ "Nuka-Girl", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_NukaGirl.BGSM", "Materials\\Roadworthy\\MC_Paint_NukaGirl.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_NukaGirl.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_NukaGirl.BGSM" },
			{ "Materials\\Roadworthy\\MC_Decal_Waxed_NukaGirl.BGSM", "Materials\\Roadworthy\\MC_Decal_Paint_NukaGirl.BGSM" }, { "Materials\\Roadworthy\\MC_WornDecal_Waxed_NukaGirl.BGSM", "Materials\\Roadworthy\\MC_WornDecal_Paint_NukaGirl.BGSM" } },
		// build 201: the paints of the Hot Rodder magazines, offered once the issue has been read (IssueFor below); made by tools\paint\hotrodder
		{ "Hot Rod Flames", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_HotRodFlames.BGSM", "Materials\\Roadworthy\\MC_Paint_HotRodFlames.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_HotRodFlames.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_HotRodFlames.BGSM" } },
		{ "Classic Flames", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_ClassicFlames.BGSM", "Materials\\Roadworthy\\MC_Paint_ClassicFlames.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_ClassicFlames.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_ClassicFlames.BGSM" } },
		{ "Hot Rod Shark", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_HotRodShark.BGSM", "Materials\\Roadworthy\\MC_Paint_HotRodShark.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_HotRodShark.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_HotRodShark.BGSM" } },
		{ "Hot Rod Pink", { "Waxed", "Satin" }, { "Materials\\Roadworthy\\MC_Waxed_HotRodPink.BGSM", "Materials\\Roadworthy\\MC_Paint_HotRodPink.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Waxed_HotRodPink.BGSM", "Materials\\Roadworthy\\MC_Worn_Paint_HotRodPink.BGSM" } },
		// build 223 (Arli: "a couple of basic colors to the original old body"): the bike as it was found, had it been black or blue; made by tools\paint\14 and 15. As the
		// original it's old either way, and has no shine
		{ "Original Black", {}, { "Materials\\Roadworthy\\MC_Old_Black.BGSM", "Materials\\Roadworthy\\MC_Old_Black.BGSM" }, { "Materials\\Roadworthy\\MC_Old_Black.BGSM", "Materials\\Roadworthy\\MC_Old_Black.BGSM" } },
		{ "Original Blue", {}, { "Materials\\Roadworthy\\MC_Old_Blue.BGSM", "Materials\\Roadworthy\\MC_Old_Blue.BGSM" }, { "Materials\\Roadworthy\\MC_Old_Blue.BGSM", "Materials\\Roadworthy\\MC_Old_Blue.BGSM" } },
	};

	inline constexpr Finish kMetalFinishes[]{
		{ "Original", {}, { kOldFile, kOldFile }, { kOldFile, kOldFile } },
		{ "Pre-War", { "Chrome", "Polished" }, { "Materials\\Roadworthy\\MC_Chrome.BGSM", "Materials\\Roadworthy\\MC_Polished.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Chrome.BGSM", "Materials\\Roadworthy\\MC_Worn_Polished.BGSM" } },
		// build 148: plating over the pre-war part; the files are the panels' too
		{ "Gold", { "Mirror", "Soft" }, { "Materials\\Roadworthy\\MC_Gold_Mirror.BGSM", "Materials\\Roadworthy\\MC_Gold_Soft.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_Gold_Mirror.BGSM", "Materials\\Roadworthy\\MC_Worn_Gold_Soft.BGSM" } },
		{ "Black Chrome", { "Mirror", "Soft" }, { "Materials\\Roadworthy\\MC_BlackChrome_Mirror.BGSM", "Materials\\Roadworthy\\MC_BlackChrome_Soft.BGSM" }, { "Materials\\Roadworthy\\MC_Worn_BlackChrome_Mirror.BGSM", "Materials\\Roadworthy\\MC_Worn_BlackChrome_Soft.BGSM" } },
	};

	constexpr std::span<const Finish> FinishesOf(std::size_t a_part)
	{
		return a_part == kPanels ? std::span<const Finish>{ kPanelFinishes } : std::span<const Finish>{ kMetalFinishes };
	}

	// Build 135: what the Modify screen offers, in its order: places in the lists above. A finish that is taken out keeps its place there, as the
	// number is in saves; a bike that wears it gets another one instead when the save is loaded.
	inline constexpr std::uint8_t kPanelsOffered[]{ 0, 24, 25, 1, 12, 3, 4, 13, 5, 14, 11, 9, 10, 15, 16, 17, 18, 19, 20, 21, 22, 23 };
	inline constexpr std::uint8_t kMetalOffered[]{ 0, 1, 2, 3 };
	inline constexpr std::uint8_t kGreen = 3, kOlive = 8;
	inline constexpr std::uint8_t kMustard = 2, kMidnightBlue = 5, kPlum = 6, kCream = 7, kWhite = 11, kOrange = 12;  // build 149: mustard, plum and cream taken out

	// Build 201 (Arli's idea): the magazines that teach the power armor's Hot Rodder paints teach the motorcycle's too. Reading one sets a stage of the
	// game's quest for all magazines, and that is all that is looked at (ModifyMenu.cpp ReadIssues): nothing of ours is saved for it, no record of the
	// game's is changed, and the issues read before the mod was there count.
	inline constexpr std::size_t kHotRodFlames = 20, kClassicFlames = 21, kHotRodShark = 22, kHotRodPink = 23, kOldBlack = 24, kOldBlue = 25;  // of the panels' finishes
	inline constexpr std::uint32_t kPerksQuest = 0x0004A09E;                                                    // in Fallout4.esm
	struct Issue
	{
		const char*   name;
		std::uint16_t stage;
		std::uint32_t message;  // build 214: what the game says as it is picked up (HotRodder.h), in Fallout4.esm
	};
	inline constexpr Issue            kIssues[]{ { "Flame Job!", 1520, 0x002049E4 }, { "Shark Paint Schemes!", 1500, 0x002049E2 }, { "Hot Pink!", 1510, 0x002049E3 } };
	inline std::atomic<std::uint32_t> issuesRead{ 0 };  // one bit per issue; looked up each time the Modify screen opens, so it stands still while the list is open

	// the issue a finish is learned from; none: -1
	constexpr int IssueFor(std::size_t a_part, std::size_t a_finish)
	{
		if (a_part == kPanels) {
			switch (a_finish) {
			case kHotRodFlames:
			case kClassicFlames:
				return 0;
			case kHotRodShark:
				return 1;
			case kHotRodPink:
				return 2;
			}
		}
		return -1;
	}

	// the lines of a part's list: a paint whose issue hasn't been read isn't there, as at the power armor station
	struct Offered
	{
		std::array<std::uint8_t, std::size(kPanelsOffered)> finish{};
		std::size_t                                         count{ 0 };

		constexpr std::size_t         size() const { return count; }
		constexpr std::uint8_t        operator[](std::size_t a_row) const { return finish[a_row]; }
		constexpr const std::uint8_t* begin() const { return finish.data(); }
		constexpr const std::uint8_t* end() const { return finish.data() + count; }
	};
	static_assert(std::size(kMetalOffered) <= std::size(kPanelsOffered));

	inline Offered OfferedOn(std::size_t a_part)
	{
		Offered    list;
		const auto known = issuesRead.load();
		for (const auto f : a_part == kPanels ? std::span<const std::uint8_t>{ kPanelsOffered } : std::span<const std::uint8_t>{ kMetalOffered }) {
			if (const int issue = IssueFor(a_part, f); issue < 0 || known & (1u << issue)) {
				list.finish[list.count++] = f;
			}
		}
		return list;
	}

	// the line of the Modify screen a finish is on; the first one if it isn't offered
	inline int RowOf(std::size_t a_part, std::size_t a_finish)
	{
		const auto offered = OfferedOn(a_part);
		for (std::size_t i = 0; i < offered.size(); ++i) {
			if (offered[i] == a_finish) {
				return static_cast<int>(i);
			}
		}
		return 0;
	}

	constexpr std::uint8_t Instead(std::size_t a_part, std::uint8_t a_finish)
	{
		if (a_part == kPanels) {
			switch (a_finish) {
			case kOlive:
				return kGreen;
			case kMustard:
				return kOrange;
			case kPlum:
				return kMidnightBlue;
			case kCream:
				return kWhite;
			}
		}
		return a_finish;
	}

	// what one part has on it; nothing set = old, as the mesh is
	struct Fit
	{
		std::uint8_t finish{ 0 };  // place in FinishesOf(part)
		std::uint8_t shine{ 0 };   // 0 or 1

		bool operator==(const Fit&) const = default;
	};
	using Look = std::array<Fit, kParts>;

	// Build 137: the material file of a finish, as it comes or weathered. Weathered is a setting for the whole bike (Holotape::Weathered); what is
	// fitted, saved and paid for is the same finish either way.
	constexpr const char* FileOf(std::size_t a_part, Fit a_fit, bool a_weathered)
	{
		const auto& finish = FinishesOf(a_part)[a_fit.finish];
		return (a_weathered ? finish.worn : finish.file)[a_fit.shine];
	}

	// build 150: the same for the panels' lettering; nothing = this finish has none
	constexpr const char* LetteringOf(Fit a_panels, bool a_weathered)
	{
		const auto& finish = kPanelFinishes[a_panels.finish];
		return (a_weathered ? finish.letteringWorn : finish.lettering)[a_panels.shine];
	}

	// the material file each part wears, and after the parts the lettering's (nothing = not shown)
	inline constexpr std::size_t kLettering = kParts;  // a place in Files, not a part: it belongs to the panels
	inline constexpr std::size_t kBagsBody = kParts + 1, kBagsStraps = kParts + 2, kBagsSteel = kParts + 3;  // build 185: the saddlebags' (Bags.h), as the lettering's
	inline constexpr std::size_t kFenders = kParts + 4;  // build 224: no file but which of them are on (Fenders::kNames)
	using Files = std::array<const char*, kParts + 5>;
	// Build 167: what a model of the bike wears before it was given its look: not known, so everything is put on once, the lettering's being hidden too.
	// Up to build 166 a model seen for the first time after a load was taken for a new one, as the mesh is made (all old, no lettering). But a load of a
	// save from the same place keeps the model it has, with what it wore: Nuka-Girl's lettering stayed on a black tank (Arli, build 166, Test 1).
	inline constexpr const char* kNotKnown = "not known";
	inline constexpr Files       kNothingKnown{ kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown, kNotKnown };
	static_assert(kNothingKnown.back() == kNotKnown);  // none left out

	// The Modify screen runs on the game's helper threads, the bike's 3D is changed on the main thread.
	inline std::atomic<Look> fitted{};  // what is on the bike; this is what gets saved
	inline std::atomic<Look> shown{};   // what its 3D should wear: the same, or the choice being looked at in the Modify screen

	// ------------------------------------------------------------------ how strong a part is (build 222, agreed with Arli, 2026-12-28)
	// Up to build 221 look and strength were one choice: the old part, or a pre-war one that takes half of every blow. Now each part that wears has a
	// Model, as power armor has, and any look goes with any strength: the original look on a strong part is what a player asked for ("rusted parts that
	// actually perform as good as restored parts"). A = the part as it was found, B = what the pre-war parts were, C and D are new. The numbers are in
	// saves (PartsSave.h): only ever add at the end. What a model takes is in BikeWear.h.
	enum Model : std::uint8_t { kModelA, kModelB, kModelC, kModelD, kModels };
	inline constexpr const char* kModelNames[kModels]{ "A", "B", "C", "D" };
	inline constexpr const char* kModelTitles[kModels]{ "Salvaged", "Restored", "Reinforced", "Military Grade" };  // build 229, Arli: "How about both?" ("Pre-War" is a finish's name)
	using Models = std::array<std::uint8_t, kParts>;
	inline std::atomic<Models> models{};       // what is on the bike
	inline std::atomic<Models> shownModels{};  // the same, or the one being looked at in the Modify screen (a broken one looks wrecked)

	// the trim is only looks
	constexpr bool HasModels(std::size_t a_part) { return a_part < kParts && a_part != kTrim; }

	// the models that are hers, a bit for each, four for a part: they stay hers and can be put on and taken off for free. A always is.
	inline std::atomic<std::uint32_t> owned{ 0 };
	constexpr std::uint32_t           OwnedBit(std::size_t a_part, std::size_t a_model) { return 1u << (a_part * kModels + a_model); }
	inline bool                       Owned(std::size_t a_part, std::size_t a_model) { return a_model == kModelA || owned & OwnedBit(a_part, a_model); }

	// ------------------------------------------------------------------ what it costs (agreed with Arli, 2026-12-12)
	// In the game's components, taken from the junk she carries. Build 76: four for the headlight (Headlight.h); build 148: gold; build 185: leather (Bags.h).
	enum Component : std::size_t { kSteel, kAluminum, kGears, kScrews, kSprings, kRubber, kOil, kAdhesive, kCloth, kAcid, kCopper, kFiberOptics, kNuclear, kCircuitry, kGold, kLeather, kFertilizer, kAntiseptic, kFiberglass, kCeramic, kComponents };  // the last three: build 227
	inline constexpr std::array<std::uint32_t, kComponents> kComponentForms{  // in Fallout4.esm
		0x0001FABD, 0x0001FA91, 0x0001FAB0, 0x0003D294, 0x0001FABC, 0x0001FAB9, 0x0001FAB4, 0x0001FAA5, 0x001223C7, 0x0001FA8C,
		0x0001FA9C, 0x0001FAA0, 0x0001FAB3, 0x0001FA9B, 0x0001FAA6, 0x0001FAAE, 0x0005A0C7, 0x0001FA96, 0x0001FAA1, 0x0001FA9A
	};
	static_assert(kComponentForms.back() != 0);

	struct Need
	{
		Component what;
		int       count;
	};

	inline constexpr std::size_t kSilver = 10, kGoldPanels = 15, kBlackChromePanels = 16, kNukaCola = 17, kSunset = 18, kNukaGirl = 19;  // of the panels' finishes; the others after Old are paints
	inline constexpr Need        kPaintCost[]{ { kOil, 2 }, { kAdhesive, 1 }, { kCloth, 1 } };
	inline constexpr Need        kSilverCost[]{ { kAluminum, 8 }, { kAcid, 2 }, { kOil, 1 } };  // black chrome's too
	inline constexpr Need        kGoldCost[]{ { kGold, 8 }, { kAcid, 2 }, { kOil, 1 } };
	inline constexpr Need        kTrimCost[]{ { kAluminum, 6 }, { kScrews, 4 } };
	inline constexpr Need        kEngineCost[]{ { kSteel, 15 }, { kAluminum, 8 }, { kGears, 6 }, { kScrews, 6 }, { kOil, 4 } };
	inline constexpr Need        kFrameCost[]{ { kSteel, 20 }, { kScrews, 6 }, { kAdhesive, 2 } };
	inline constexpr Need        kForkCost[]{ { kSteel, 10 }, { kSprings, 4 }, { kRubber, 2 }, { kScrews, 2 } };
	inline constexpr Need        kWheelsCost[]{ { kRubber, 10 }, { kSteel, 8 }, { kScrews, 4 } };
	inline constexpr std::size_t kMostNeeds = 5;

	// Build 222: what a model costs. B is the pre-war part of build 48 (for the panels twice their repair: up to 221 any paint made them pre-war, now paint
	// is only paint), C and D as the power armor's grow: more aluminum and adhesive. Four things at most, two perks stand beside them.
	inline constexpr Need kPanelsB[]{ { kSteel, 16 }, { kScrews, 6 }, { kAdhesive, 4 } };
	inline constexpr Need kPanelsC[]{ { kAluminum, 10 }, { kScrews, 6 }, { kAdhesive, 5 } };
	inline constexpr Need kPanelsD[]{ { kAluminum, 16 }, { kScrews, 8 }, { kAdhesive, 8 }, { kCircuitry, 2 } };
	inline constexpr Need kEngineC[]{ { kAluminum, 12 }, { kGears, 8 }, { kScrews, 8 }, { kOil, 6 } };
	inline constexpr Need kEngineD[]{ { kAluminum, 18 }, { kGears, 12 }, { kCircuitry, 4 }, { kNuclear, 4 } };
	inline constexpr Need kFrameC[]{ { kSteel, 15 }, { kAluminum, 10 }, { kScrews, 8 }, { kAdhesive, 5 } };
	inline constexpr Need kFrameD[]{ { kSteel, 20 }, { kAluminum, 18 }, { kScrews, 10 }, { kAdhesive, 8 } };
	inline constexpr Need kForkC[]{ { kAluminum, 8 }, { kSprings, 6 }, { kRubber, 3 }, { kScrews, 4 } };
	inline constexpr Need kForkD[]{ { kAluminum, 14 }, { kSprings, 8 }, { kRubber, 4 }, { kCircuitry, 2 } };
	inline constexpr Need kWheelsC[]{ { kRubber, 12 }, { kAluminum, 8 }, { kScrews, 6 }, { kAdhesive, 4 } };
	inline constexpr Need kWheelsD[]{ { kRubber, 16 }, { kAluminum, 14 }, { kScrews, 8 }, { kAdhesive, 8 } };

	constexpr std::span<const Need> CostOf(std::size_t a_part, std::size_t a_model)
	{
		using S = std::span<const Need>;
		constexpr S cost[kParts][kModels]{
			{ {}, kPanelsB, kPanelsC, kPanelsD },
			{},
			{ {}, kEngineCost, kEngineC, kEngineD },
			{ {}, kFrameCost, kFrameC, kFrameD },
			{ {}, kForkCost, kForkC, kForkD },
			{ {}, kWheelsCost, kWheelsC, kWheelsD },
		};
		return a_part < kParts && a_model < kModels ? cost[a_part][a_model] : S{};
	}

	// what a model costs now; nothing for one that is hers
	inline std::span<const Need> ModelPrice(std::size_t a_part, std::size_t a_model) { return Owned(a_part, a_model) ? std::span<const Need>{} : CostOf(a_part, a_model); }

	// and the perks it takes to build it, as the power armor's: none for B, Armorer 1 for its C, 3 for its E, always with Science! 1
	constexpr std::span<const Perks::Which> ModelPerks(std::size_t a_model)
	{
		constexpr static Perks::Which c[]{ Perks::kArmorer1, Perks::kScience1 }, d[]{ Perks::kArmorer3, Perks::kScience1 };
		return a_model == kModelC ? std::span<const Perks::Which>{ c } : a_model == kModelD ? std::span<const Perks::Which>{ d } : std::span<const Perks::Which>{};
	}

	// Build 148 (agreed with Arli, 2026-12-18): gold and black chrome on the other parts are plating over the pre-war part, so she needs that one
	// first. Paid each time, like paint; back to the plain pre-war part is free, and nothing new is saved. Build 222: the part has to be a Model B or
	// better; the part as it was found (A) only has its original look. The trim, which has no model, stays as it was.
	inline constexpr std::size_t kPreWar = 1, kGoldPlating = 2, kBlackChromePlating = 3;  // of the metal's finishes
	inline constexpr Need        kGoldPlatingCost[]{ { kGold, 3 }, { kAcid, 2 } };
	inline constexpr Need        kBlackChromePlatingCost[]{ { kAluminum, 3 }, { kAcid, 2 } };
	static_assert(std::size(kPanelFinishes) == kOldBlue + 1 && std::size(kMetalFinishes) == kBlackChromePlating + 1);

	// the pre-war trim has been built: it stays hers and can be put on and taken off for free. Saved. Up to build 221 a bit for each part.
	inline std::atomic<std::uint32_t> built{ 0 };

	// build 148: the pre-war part is missing that this plating goes over; build 222: or that this look is one of
	inline bool NeedsPreWar(std::size_t a_part, std::size_t a_finish)
	{
		return a_part == kTrim ? a_finish > kPreWar && !(built & (1u << kTrim)) : a_part != kPanels && a_finish != 0 && models.load()[a_part] == kModelA;
	}

	// puts a model on the bike; one that is as it was found has only its original look (paint stays on the panels)
	inline void FitModel(std::size_t a_part, std::uint8_t a_model)
	{
		auto now = models.load();
		now[a_part] = a_model;
		owned |= OwnedBit(a_part, a_model);
		models = now;
		shownModels = now;
		if (a_part != kPanels && a_model == kModelA) {
			auto look = fitted.load();
			look[a_part] = {};
			fitted = look;
			shown = look;
		}
	}

	// what putting this look on the bike costs now; nothing = free: the original, what is on already (the shine alone), and the pre-war look, which comes with the
	// model (the trim's: once built)
	inline std::span<const Need> PriceOf(std::size_t a_part, std::size_t a_finish)
	{
		if (a_finish == 0 || fitted.load()[a_part].finish == a_finish) {
			return {};
		}
		if (a_part != kPanels && a_finish > kPreWar) {
			return a_finish == kGoldPlating ? std::span<const Need>{ kGoldPlatingCost } : std::span<const Need>{ kBlackChromePlatingCost };
		}
		if (a_part == kTrim && built & (1u << kTrim)) {
			return {};
		}
		switch (a_part) {
		case kPanels:
			return a_finish == kGoldPanels                                ? std::span<const Need>{ kGoldCost } :
			       a_finish == kSilver || a_finish == kBlackChromePanels ? std::span<const Need>{ kSilverCost } :
			                                                               std::span<const Need>{ kPaintCost };
		case kTrim:
			return kTrimCost;
		default:
			return {};
		}
	}
}
