#include "Pieces.h"

#include "BikeLook.h"
#include "BikeWear.h"
#include "Fenders.h"
#include "Hooks.h"
#include "Platform.h"

#include <algorithm>
#include <array>
#include <random>
#include <utility>

namespace Pieces
{
	namespace
	{
		struct Piece
		{
			std::size_t          part;
			const char*          model;
			const char*          node;  // what it hangs on
			std::array<float, 3> at;    // from there, game units
			std::array<float, 9> turn;  // rows; the columns are the piece's own axes
			std::array<float, 3> way;   // out
		};
		constexpr Piece kPieces[]{
#include "Pieces.inc"
		};

		constexpr float kSeconds = 60.0f;       // then it fades within the last second (fDebrisFadeTime)
		// game units a second (70 = 1 m). Most come down 1 to 2 m from the bike; build 71 had them 1.4 times as fast, too far for Arli
		constexpr float kOut[]{ 85.0f, 180.0f };
		constexpr float kUp[]{ 85.0f, 195.0f };
		constexpr float kAside = 42.0f;
		constexpr float kSpin[]{ 280.0f, 700.0f };  // the game scales this one like the speed: 4 to 10 radians a second

		std::array<RE::BSModelDB::Handle, std::size(kPieces)> held{};

		bool Load(std::size_t a_which)
		{
			if (!held[a_which]) {
				RE::BSModelDB::DBTraits::ArgsType args{};  // as the game asks for a piece's model (76C390), but without its red "missing" sign
				args.prepareAfterLoad = args.performProcess = args.createFadeNode = args.loadTextures = 1;
				if (RE::BSModelDB::Demand(kPieces[a_which].model, held[a_which], args) != RE::BSResource::ErrorCode::kNone) {
					return false;
				}
			}
			return held[a_which] != nullptr;
		}

		void LetGo(std::size_t a_which)
		{
			LetGoOf(held[a_which]);
		}

		// where the game hangs a piece: the fifth node under the cell's. It takes it for granted
		bool HasRoom(const RE::TESObjectCELL* a_cell)
		{
			const auto loaded = a_cell ? a_cell->loadedData : nullptr;
			const auto node = loaded ? loaded->cell3D.get() : nullptr;
			return node && node->children.capacity() > 4 && node->children[4] && a_cell->GetbhkWorld();
		}

		std::mt19937& Dice()
		{
			static std::mt19937 dice{ std::random_device{}() };
			return dice;
		}
		float Between(float a_low, float a_high) { return std::uniform_real_distribution<float>{ a_low, a_high }(Dice()); }

		RE::NiPoint3 Turned(const RE::NiMatrix3& a_by, float a_x, float a_y, float a_z)  // the game's matrices: each row is one of its own axes in the world
		{
			return { a_x * a_by.entry[0].x + a_y * a_by.entry[1].x + a_z * a_by.entry[2].x,
				a_x * a_by.entry[0].y + a_y * a_by.entry[1].y + a_z * a_by.entry[2].y,
				a_x * a_by.entry[0].z + a_y * a_by.entry[1].z + a_z * a_by.entry[2].z };
		}

		bool Throw(const Piece& a_piece, const RE::NiAVObject* a_node, RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_speed)
		{
			const auto& from = a_node->world;
			const auto  off = Turned(from.rotate, a_piece.at[0], a_piece.at[1], a_piece.at[2]);
			const RE::NiPoint3 at{ from.translate.x + off.x * from.scale, from.translate.y + off.y * from.scale, from.translate.z + off.z * from.scale };
			RE::NiMatrix3      turn;
			for (std::size_t i = 0; i < 3; ++i) {
				const auto axis = Turned(from.rotate, a_piece.turn[i], a_piece.turn[3 + i], a_piece.turn[6 + i]);
				turn.entry[i] = { axis.x, axis.y, axis.z, 0.0f };
			}
			const auto         way = Turned(from.rotate, a_piece.way[0], a_piece.way[1], a_piece.way[2]);
			const float        out = Between(kOut[0], kOut[1]);
			const RE::NiPoint3 speed{ a_speed.x + way.x * out + Between(-kAside, kAside), a_speed.y + way.y * out + Between(-kAside, kAside), a_speed.z + way.z * out + Between(kUp[0], kUp[1]) };
			RE::NiPoint3       spin{ Between(-1.0f, 1.0f), Between(-1.0f, 1.0f), Between(-1.0f, 1.0f) };
			const float        turns = Between(kSpin[0], kSpin[1]) / std::max(std::sqrt(spin.x * spin.x + spin.y * spin.y + spin.z * spin.z), 0.1f);
			spin = { spin.x * turns, spin.y * turns, spin.z * turns };

			// The game's own call for the bits of a broken object (42D500): cell, seconds, model, whose (nobody's), place, rotation, speed, spin,
			// scale, not from the pool, not counted with the shell casings (at 25 the oldest go), not in first person
			using make_t = RE::BSTempEffect* (*)(void*, RE::TESObjectCELL*, float, const char*, RE::TESObjectREFR*, const RE::NiPoint3*, const RE::NiMatrix3*, const RE::NiPoint3*, const RE::NiPoint3*, float, bool, bool, bool);
			static REL::Relocation<make_t> make{ REL::ID(2212059) };
			constexpr std::size_t          kSize = 0x48;
			const auto                     room = RE::malloc(kSize);
			if (!room) {
				return false;
			}
			const RE::NiPointer<RE::BSTempEffect> piece{ make(room, a_cell, kSeconds, a_piece.model, nullptr, &at, &turn, &speed, &spin, 1.0f, false, false, false) };
			return *reinterpret_cast<RE::NiAVObject* const*>(reinterpret_cast<const std::byte*>(piece.get()) + 0x30) != nullptr;  // its 3D; the game's list holds it from here on
		}
	}

	void LetGoOf(RE::BSModelDB::Handle& a_held)
	{
		if (Hooks::OldGame()) {  // 1.10.163 has this inside each of its callers; what they do: the last one to hold it puts it on the list of those to be let go
			using release_t = void (*)(std::byte*, RE::BSModelDB::Handle);
			static REL::Relocation<std::byte**> models{ REL::ID(45807) };   // 58CD0A0; the list of models is at +100, as now
			static REL::Relocation<release_t>   release{ REL::ID(210964) };  // EA70
			if (const auto was = std::exchange(a_held, nullptr); was && *models) {
				release(*models + 0x100, was);
			}
			return;
		}
		using func_t = RE::BSModelDB::Handle* (*)(RE::BSModelDB::Handle*, RE::BSModelDB::Handle);
		static REL::Relocation<func_t> assign{ REL::ID(2197682) };  // 43DD50
		assign(&a_held, nullptr);
	}

	void KeepReady(bool a_wanted)
	{
		static bool        wanted = false;
		static double      since = 0.0, took = 0.0, worst = 0.0;
		static std::size_t next = 0, missing = 0;
		if (a_wanted != wanted) {
			wanted = a_wanted;
			since = Platform::NowSeconds();
			took = worst = 0.0;
			next = missing = 0;
			if (!wanted) {
				for (std::size_t i = 0; i < held.size(); ++i) {
					LetGo(i);
				}
				REX::INFO("pieces: models let go");
			}
		}
		if (!wanted || next >= held.size() || Platform::NowSeconds() - since < 2.0) {  // their textures come first (KeepWreckReady)
			return;
		}
		const double start = Platform::NowSeconds();
		if (!Load(next)) {
			++missing;
			REX::WARN("pieces: can't read Meshes\\{}", kPieces[next].model);
		}
		const double ms = (Platform::NowSeconds() - start) * 1000.0;
		took += ms;
		worst = std::max(worst, ms);
		if (++next == held.size()) {
			REX::INFO("pieces: {} models ready, {} missing; {:.1f} ms in all, {:.1f} at most", held.size() - missing, missing, took, worst);
		}
	}

	void Throw(std::uint32_t a_parts, RE::NiAVObject* a_bike, RE::TESObjectCELL* a_cell, const RE::NiPoint3& a_speed)
	{
		if (!a_bike || !HasRoom(a_cell)) {
			REX::INFO("pieces: {}: none, the bike's place isn't loaded", BikeWear::Names(a_parts));
			return;
		}
		const double start = Platform::NowSeconds();
		int          thrown = 0, problems = 0;
		for (std::size_t i = 0; i < std::size(kPieces); ++i) {
			if (!(a_parts >> kPieces[i].part & 1)) {
				continue;
			}
			// build 224: nothing comes off a fender that isn't there: the fourth panel piece starts at the rear one, those on the lower fork at the front one
			const bool front = std::string_view{ kPieces[i].node } == "MC_ForkLower";
			if (kPieces[i].part == BikeLook::kPanels && ((front && !Fenders::On(Fenders::fitted, Fenders::kFront)) || (i == 3 && !Fenders::On(Fenders::fitted, Fenders::kRear)))) {
				continue;
			}
			const auto node = a_bike->GetObjectByName(RE::BSFixedString(kPieces[i].node));
			if (node && Load(i) && Throw(kPieces[i], node, a_cell, a_speed)) {
				++thrown;
			} else {
				++problems;
			}
		}
		REX::INFO("pieces: {}: {} thrown, {} problems, {:.1f} ms, in cell {:08X}, the bike going {:.0f} km/h", BikeWear::Names(a_parts), thrown, problems,
			(Platform::NowSeconds() - start) * 1000.0, a_cell->GetFormID(), std::sqrt(a_speed.x * a_speed.x + a_speed.y * a_speed.y + a_speed.z * a_speed.z) / 70.0f * 3.6f);
	}
}
