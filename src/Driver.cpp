// Game glue for the drivable/rideable crate: per-frame hook, keys, spawning,
// ray casts through bhkPickData, rendering through the reference, riding,
// and save/load (since build 18 the game saves the bike itself; the F4SE co-save names it and keeps the core).

#include "Driver.h"
#include "CoreDrain.h"
#include "CrashLog.h"
#include "BikeIcon.h"
#include "Bags.h"
#include "BikeLook.h"
#include "BikeShape.h"
#include "BikeWear.h"
#include "BulletHoles.h"
#include "DoorTrack.h"
#include "EngineHeat.h"
#include "Dust.h"
#include "ExtraBones.h"
#include "Distance.h"
#include "Fenders.h"
#include "FlameColors.h"
#include "FootDown.h"
#include "GameKeys.h"
#include "GetOffButton.h"
#include "Gunfire.h"
#include "Headlight.h"
#include "Holotape.h"
#include "HotRodder.h"
#include "Salvage.h"
#include "Hooks.h"
#include "Injector.h"
#include "KneelView.h"
#include "LookLimit.h"
#include "MapMarker.h"
#include "ModifyMenu.h"
#include "Mods.h"
#include "MountMove.h"
#include "Pieces.h"
#include "Quest.h"
#include "PartsSave.h"
#include "Passenger.h"
#include "Ram.h"
#include "RideCamera.h"
#include "Smoke.h"
#include "TailLight.h"
#include "Tips.h"
#include "TyreWear.h"
#include "WaterEngine.h"
#include "WaterLost.h"
#include "WaterSplash.h"
#include "Recorder.h"
#include "EngineNoise.h"
#include "Rumble.h"
#include "Saddlebags.h"
#include "SideStand.h"
#include "StayOut.h"

#include "RE/B/BSFadeNode.h"
#include "RE/B/bhkCharacterController.h"
#include "RE/B/bhkNPCollisionObject.h"
#include "RE/B/bhkPhysicsSystem.h"
#include "RE/L/LOADED_CELL_DATA.h"
#include "RE/C/CFilter.h"
#include "RE/H/hkContainerHeapAllocator.h"
#include "RE/H/hknpBSWorld.h"
#include "RE/H/hknpBody.h"
#include "RE/H/hknpCollisionResult.h"
#include "RE/B/bhkUtilFunctions.h"
#include "RE/H/hknpPhysicsSystemData.h"
#include "RE/M/MiddleHighProcessData.h"
#include "RE/A/AIProcess.h"
#include "RE/B/BSGraphics.h"
#include "RE/B/BSTimer.h"
#include "RE/C/Calendar.h"
#include "RE/P/PlayerCamera.h"
#include "RE/P/PowerArmor.h"
#include "RE/T/TESIdleForm.h"
#include "RE/T/ThirdPersonState.h"
#include "RE/B/BSAudioManager.h"
#include "RE/B/BSFlattenedBoneTree.h"
#include "RE/U/UI.h"
#include "RE/I/IMenu.h"
#include "RE/H/HitData.h"
#include "RE/H/HUDMenu.h"
#include "RE/P/ProcessLists.h"
#include "RE/T/TESRace.h"
#include "Scaleform/G/GFx_Viewport.h"
#include "RE/B/BSSoundHandle.h"
#include "RE/B/BGSSoundDescriptorForm.h"
#include "RE/T/TESActivateEvent.h"
#include <atomic>
#include <mutex>
#include <cstring>

#include "EulerFit.h"
#include "Platform.h"
#include "RidePerks.h"
#include "RiderPose.h"
#include "RestPose.inc"
#include "Settings.h"
#include "Vehicle.h"

namespace Driver
{
	namespace
	{
		using Moto::Vec3;
		using VMath::Mat3;
		using VMath::Quat;

		constexpr float kUnitsPerMetre = 70.0f;

		// Actor::Update(float) (RE/A/Actor.h). PlayerCharacter overrides this slot
		// (checked against the Actor vtable in Fallout4.exe 1.11.240).
		constexpr std::size_t kUpdateVfunc = 0xCF;

		// co-save
		constexpr std::uint32_t kCoSaveID = 'RDWY';
		constexpr std::uint32_t kRecordCrate = 'CRAT';
		constexpr std::uint32_t kRecordVersion = 1;
		constexpr std::uint32_t kRecordCore = 'CORE';  // the bike's fusion core: present (u32), charge (float)
		constexpr std::uint32_t kRecordCoreVersion = 1;
		constexpr std::uint32_t kRecordBike = 'BIKE';  // build 18: the bike reference's form ID (u32); the game saves the bike itself
		constexpr std::uint32_t kRecordBikeVersion = 1;
		constexpr std::uint32_t kRecordLook = 'LOOK';  // build 47: what each part has on it (finish, shine; in BikeLook's order)
		constexpr std::uint32_t kRecordLookVersion = 1;
		constexpr std::uint32_t kRecordBuilt = 'BULT';  // build 48: the pre-war parts she has built, one bit per part (u32)
		constexpr std::uint32_t kRecordBuiltVersion = 1;
		constexpr std::uint32_t kRecordWear = 'WEAR';  // build 55: how worn each part is (PartsSave::OldLost: two floats per part, in BikeLook's order)
		constexpr std::uint32_t kRecordWearVersion = 1;
		constexpr std::uint32_t kRecordParts = 'MODL';  // build 222: each part's Model, those that are hers and how worn each is (PartsSave::Parts); the two records above go on for 1.5.0
		constexpr std::uint32_t kRecordPartsVersion = 1;
		constexpr std::uint32_t kRecordTape = 'TAPE';  // build 60: the holotape's settings, and whether she has been given it (Holotape::Saved, u32)
		constexpr std::uint32_t kRecordTapeVersion = 1;
		constexpr std::uint32_t kRecordRecovery = 'RCVY';  // build 133: the game's days passed at the last Emergency Recovery (float); only there once one was done
		constexpr std::uint32_t kRecordRecoveryVersion = 1;
		constexpr std::uint32_t kRecordLost = 'LOST';  // build 145: the game's days passed when the lost bike is back (float); only there while it's lost
		constexpr std::uint32_t kRecordLostVersion = 1;
		constexpr std::uint32_t kRecordTips = 'TIPS';  // build 154: the first-time tips she has had (Tips::Teller::had, u32)
		constexpr std::uint32_t kRecordTipsVersion = 1;
		constexpr std::uint32_t kRecordLamp = 'LITE';  // build 76: the headlight (SavedLamp)
		constexpr std::uint32_t kRecordLampVersion = 1;
		constexpr std::uint32_t kRecordBags = 'BAGS';  // build 185: the saddlebags' kinds she has built and the one on the bike (Bags::Saved); what is in them the game saves
		constexpr std::uint32_t kRecordBagsVersion = 1;
		constexpr std::uint32_t kRecordDistance = 'DIST';  // build 225: how far she has ridden in all, and the perks she has for it (Distance::Saved)
		constexpr std::uint32_t kRecordDistanceVersion = 1;
		constexpr std::uint32_t kRecordSalvage = 'SALV';  // build 249: the world's motorcycles she has emptied and when (so many Salvage::Entry); only there if there are any
		constexpr std::uint32_t kRecordSalvageVersion = 1;
		constexpr std::uint32_t kRecordFenders = 'FEND';  // build 224: which fenders are on (Fenders::Kind)
		constexpr std::uint32_t kRecordFendersVersion = 1;
		constexpr std::uint32_t kRecordFlame = 'FLAM';  // build 192: the flame's colours she has built and the one that burns (Flame::Saved)
		constexpr std::uint32_t kRecordFlameVersion = 1;
		struct SavedLamp
		{
			std::uint32_t built;   // the types she has built, one bit each (Headlight::Type)
			std::uint8_t  fitted;  // the type on the bike
			std::uint8_t  on;      // the switch
			std::uint16_t unused;
		};
		static_assert(sizeof(SavedLamp) == 8);

		// Build 133: how the bike rides now is how it rode with the holotape's speed boost on (builds 60 to 132; Arli rode the whole map with it): 67 km/h on a
		// road instead of 56. Times the engine's force and the top speed of the ini, which stay as they are: the engine sound's pitch goes by the same number.
		constexpr float kRideBoost = 1.2f;

		// ray layers tried in order when the preferred one misses
		// 30 char controller, 41 LOS, 42 pathing pick, 46 dropping pick, 40 item picker, 1 static, 0 unidentified
		constexpr int kLayerCandidates[] = { 30, 41, 42, 46, 40, 1, 0 };

		struct KeyEdge
		{
			bool down{ false };

			bool Pressed(int a_vk, bool a_allowed)
			{
				const bool now = a_allowed && Platform::KeyDown(a_vk);
				const bool pressed = now && !down;
				down = now;
				return pressed;
			}
		};

		// where the crate is, independent of the reference (survives save/load)
		struct SavedCrate
		{
			bool          valid{ false };
			std::uint32_t worldFormID{ 0 };
			std::uint32_t interiorFormID{ 0 };
			Vec3          pos;
			Quat          rot;
		};

		struct CrateRecord  // on-disk layout, version 1
		{
			std::uint32_t worldFormID;
			std::uint32_t interiorFormID;
			float         pos[3];
			float         rot[4];  // w x y z
		};
		static_assert(sizeof(CrateRecord) == 36);

		// Build 49: where she is in working on the bike and getting up again. Build 50: she's put in place at once, seen from a fixed place.
		// Build 242: put there standing, a step from the spot, she kneels down (kDown), the list open meanwhile
		struct Kneel
		{
			enum Phase { kNone, kReady, kStart, kDown, kWork, kUp };
			Phase  phase{ kNone };
			double since{ 0.0 };     // when this phase began
			double next{ 0.0 };      // when the animation is asked for again, or she turns the wrench, or goes back from that to working
			int    tries{ 0 };       // how often the animation was asked for
			double played{ 0.0 };    // when the last animation was asked for
			bool   turning{ false };
			bool   measured{ false };  // written to the log where she ended up
			bool   bikeLeft{ false };  // she's on the bike's left side
			double stillFor{ 0.0 };  // since when the animation hasn't had hold of her
			RE::NiPoint3 spot;       // where she kneels, game units
			RE::NiPoint3 stand;      // build 242: a step back from it, where she's drawn as she begins to kneel down
			bool   steps{ false };   // she kneels down from there; false: there's no room for it, she's there kneeling at once
			float  heading{ 0.0f };  // and which way she faces then
			RE::NiPoint3 before;     // where she was the frame before
			double stoodUp{ 0.0 };   // build 241: when she was last asked to stand up from sneaking
			float  skip{ 0.0f };     // seconds to add to her next animation step
			float  moved{ 0.0f };    // build 242: how long her animation has run, by the game's clock (slower than ours under Jet, faster in the old game over 60 frames)
			bool          heldView{ false };   // build 243: there's just the list, with the mouse's pointer on it: the mouse doesn't turn the view
			bool          fixedView{ false };  // the camera stands at 'eye' and looks along 'look'
			RE::NiPoint3  eye;
			RE::NiMatrix3 look;      // rows: its right, forward and up
		};

		// Build 129: the quest's repair of the old motorcycle: she kneels at it as for Modify, and the rideable one is put in its place
		struct Repair
		{
			bool                on{ false };
			bool                done{ false };     // the rideable one stands there
			bool                standing{ false }; // she can't kneel there and works on her feet
			double              since{ 0.0 };      // asked for then; on her feet: at work since then
			RE::ObjectRefHandle old;               // the old motorcycle
		};

		// build 53: putting a core in, seen through her own eyes
		struct Insert
		{
			enum Phase { kNone, kReady, kAsk, kPlay };
			Phase        phase{ kNone };
			float        t{ 0.0f };          // seconds in this phase, the game's time
			float        asked{ 0.0f };      // when the animation was asked for last
			int          tries{ 0 };
			bool         ownEyes{ false };   // the view is first person for it
			bool         fromFirst{ false }; // she was seen through her own eyes before it too (build 79: the view goes back to that)
			bool         over{ false };      // the riding view comes back with the game's next update
			bool         placed{ false };    // she stands at 'at'
			RE::NiPoint3 at;
			float        tiltBefore{ 0.0f }, lookBefore{ 0.0f };  // the player's own view: how far down, and which way (compass)
			float        worst{ 0.0f };      // how far the game's own camera place was off at most (log)
			bool         measured{ false };  // written to the log where the core went in
		};

		// build 79: riding seen through her own eyes (FirstPersonView)
		struct FirstPersonRide
		{
			bool            on{ false };        // her view is placed at her eyes each frame
			bool            stateRan{ false };  // the game's first-person camera update ran in this player update (SitLookHook was called)
			bool            haveOld{ false };   // and what it made of the view then, before the bike moved:
			RE::NiQuaternion qOld{};            //   the first-person state's turn (GetRotation)
			RE::NiMatrix3   rootOld{};          //   and the turn it gave the camera root (that one with the camera's own shake)
			// her first-person body: its root, its "Root" bone, its "Camera" bone, and the node the game takes the view from
			RE::NiAVObject* body{ nullptr };
			RE::NiAVObject* rootBone{ nullptr };
			RE::NiAVObject* camBone{ nullptr };
			RE::NiAVObject* nicam{ nullptr };
			bool            bad{ false };       // they aren't as expected: the view is left to the game
			bool            saved{ false };     // the two values changed, as they were, to be put back
			RE::NiPoint3    rootT0{};
			RE::NiMatrix3   camR0{};
			float           thirdPitch{ 0.0f }; // the view from outside: how far down it looked, for going back to it on this ride
			bool            haveThirdPitch{ false };
			// what was written in the last placement, to see at the next frame's start what was drawn (reads only)
			bool            wrote{ false };
			RE::NiPoint3    wroteRootT{}, wroteNicamT{}, wroteView{};
			RE::NiMatrix3   wroteCamR{}, wroteBodyR{};
			// for the log, once a second
			float         headDown{ 0.0f }, headRoll{ 0.0f }, headTurn{ 0.0f };
			float         gameSpot{ 0.0f }, maxGameSpot{ 0.0f };   // the game's own place for the view, from her eyes (units)
			float         step{ 0.0f }, maxStep{ 0.0f };           // how far the view moved from one frame to the next (units)
			float         drawnGap{ 0.0f }, bodyTurnGap{ 0.0f }, viewGap{ 0.0f }, drawnView{ 0.0f };
			std::uint32_t rootRewritten{ 0 }, camRewritten{ 0 };
			std::uint32_t looks{ 0 }, yawGates{ 0 }, pitchLocks{ 0 }, offThread{ 0 }, placed{ 0 };
			float         turnYaw{ 3.14159265f }, turnPitch{ 3.14159265f };  // build 79c: her turn speed on foot (OnFootTurnSpeed), rad/s
			float         lookTurned{ 0.0f }, lookTilted{ 0.0f }, lookHeld{ 0.0f };  // 79c, for the log: how far she looked aside and up/down (rad), the stick held all the way (s)
			RE::NiPoint3  lastView{};
			bool          haveLastView{ false };
			// build 105: the Pip-Boy up (PipboyView): her arms, the Camera bone's turn and the look are the game's meanwhile
			bool          pipboy{ false };       // seen up at the last placement
			bool          pipLookKept{ false };  // her look as it came up, put back when it's away (SitLookHook)
			float         pipAside{ 0.0f }, pipDown{ 0.0f };
			double        pipSince{ 0.0 };
			std::uint32_t pipFrames{ 0 };
			Vec3          pausedEye{};            // build 107: her eyes at the last placement (from her position), for the paused frames
			bool          pausedEyeOk{ false };
			std::uint32_t pausedPlaced{ 0 };      // build 107: paused frames her eyes were kept at the seat in, while the Pip-Boy was up

			// build 80: her first-person arms, posed where her body's arms are (on the grips). The spine down to the chest is only
			// read, for the chest's place; the arms, their twist bones and the fingers are written.
			struct ArmBone
			{
				RE::NiAVObject*                          node{ nullptr };  // the bone's node (a skeleton without a bone tree), or
				RE::BSFlattenedBoneTree::FlattenedBone*  flat{ nullptr };  // its entry in the bone tree (its node counts if it has one)
				int                                      parent{ -1 };     // the rider bone it hangs on, -1 = the Root bone
				RE::NiTransform                          local0{};         // as it was before the first write, to be put back
				RE::NiTransform                          wrote{};          // the last write
				bool                                     saved{ false };   // local0 is held (written at least once)
			};
			std::array<ArmBone, Rider::kBoneCount> arm{};
			const RE::NiAVObject*    armsFor{ nullptr };      // the first-person body they were found on
			RE::BSFlattenedBoneTree* armTree{ nullptr };      // its bone tree then (none: the bones are nodes),
			const void*              armTreeBones{ nullptr }; // the tree's bones and how many: found again if they change
			int                      armTreeCount{ 0 };
			bool                     armsOk{ false };         // the arms and the spine above them found where expected
			int                      armCount{ 0 };           // bones written each frame
			bool                     armsWrote{ false };      // written in the last placement
			RE::NiPoint3             wroteHand[2]{};          // where the hands were put then (from her position, as her first-person body)
			int                      placesDone{ 0 };         // build 80d: her first-person bones whose places were worked out then,
			int                      placesHung{ 0 };         // and the things hung on them that aren't bones (each with what is under it)
			// for the log, once a second
			std::uint32_t armsPosed{ 0 }, armRewritten{ 0 };
			std::uint32_t pipShown{ 0 };                      // build 244: how often her first-person Pip-Boy was switched back on,
			bool          pipNoted{ false };                  //   said once each time the view goes to her eyes
			int           armsByGame{ 0 };                    // the most bones the game's animation had set since the last write
			float         handGap{ 0.0f };                    // drawn hands from where they were put (units)

			// build 80e: the copy of the bike's handlebar drawn with her arms (Handlebar1st)
			RE::NiPointer<RE::NiNode>     bars;                  // the copy, while it hangs (made when hung, let go when taken off)
			RE::NiPointer<RE::NiAVObject> barsOn;                // the first-person body it hangs on, held until it is taken off that one
			RE::BSGeometry*               barsShape{ nullptr };  // its shape (in bars)
			const char*                   barsWears{ nullptr };  // the material file it wears
			const RE::NiAVObject*         barsFor{ nullptr };    // build 91: the bike's 3D whose fork it copies (only compared; a new 3D, a new copy)
			bool                          barsFailed{ false };   // the model couldn't be read or isn't as made: not tried again (logged)
			bool                          barsHaveLast{ false }; // placed before, at barsLast: where it was drawn in the frame before,
			RE::NiTransform               barsLast{};            //   for the game's drawing (what moved since)
			bool                          barsWrote{ false };    // placed in the last placement,
			RE::NiPoint3                  barsFrom{};            //   from her position then
			// for the log, once a second
			std::uint32_t barsPlaced{ 0 }, barsDrawn{ 0 }, barsOutside{ 0 };
			float         barsGap{ 0.0f }, barsTurnGap{ 0.0f };  // DRAWN: the copy from the bike's fork (units, deg)
			float         bodyRadius{ 0.0f };                    // her first-person body's bound (units, the least seen)
		};

		// build 182: the bones another mod's skeleton has between one of ours and the one it belongs on, the lowest first (ExtraBones.h); as nodes: the game makes a
		// node for every bone above one that has a node (ID 2270070)
		struct Between
		{
			std::array<RE::NiAVObject*, ExtraBones::kMost> node{};
			int                                            count{ 0 };
		};

		struct State
		{
			bool                                        settingsLoaded{ false };
			RE::ObjectRefHandle                         crate;
			RE::ObjectRefHandle                         oldCrate;  // kept visible until the replacement has 3D (no blink)
			Moto::Vehicle                               vehicle;
			bool                                        riding{ false };
			bool                                        awake{ false };   // physics running
			bool                                        fallNoted{ false };  // build 101: this fall's "left to land" is in the log
			float                                       restTime{ 0.0f };
			int                                         rayLayer{ -1 };   // preferred layer
			RE::BSTSmartPointer<RE::BSInputEnableLayer> inputLayer;
			bool                                        inputBlocked{ false };
			bool                                        modifyOpen{ false };  // build 44: the Modify screen is open
			int                                         lit{ -1 };            // build 51: the line of its list whose part is lit up, -1 = none
			const RE::NiAVObject*                       litRoot{ nullptr };   // and the 3D it was lit on (only compared)
			Kneel                                       kneel;                // build 49
			Repair                                      repair;               // build 129
			std::atomic<bool>                           repairRequested{ false };  // she activated the old motorcycle
			std::int32_t                                blockedBits{ 0 };
			RE::BSInputEnableLayer*                     pipboyLayer{ nullptr };  // build 12: held (one reference) only while riding or (44) while the Modify screen is open
			std::uint32_t                               pipboyOthers{ 0 };        // what that layer switches off besides the Pip-Boy (OTHER_EVENT_FLAG)
			std::uint32_t                               pipboyUser{ 0 };          // build 82: and of the user events (USER_EVENT_FLAG): the Pip-Boy, and VATS while riding
			bool                                        switchedToThirdPerson{ false };
			float                                       playerHeading{ 0.0f };

			SavedCrate    saved;           // last known crate placement (for the co-save and respawning)
			std::uint32_t savedBikeID{ 0 };  // build 18: the bike reference the co-save names, picked up on the first frame after a load
			bool          awaitingSavedBike{ false };  // build 19: that bike isn't in memory yet (a save from before 19, bike left away)
			double        awaitNearSince{ 0.0 };       // build 19: since when she's been near where it was saved, still no bike
			bool                       leftoverScanDue{ false };  // build 22: after a load, look once for bikes earlier builds left behind
			std::vector<std::uint32_t> leftoverCells;             // build 22: attached cells already looked through since that load

			KeyEdge reloadKey, hudKey, recordKey;
			// Activate to get on (event sink sets the request), hold Activate to get off
			std::atomic<bool> mountRequested{ false };
			double            lastDismount{ -10.0 };
			// build 139: the water the bike is in
			struct Water
			{
				float  surface{ Moto::DriveInput::kDry };  // m, world z
				float  depth{ 0.0f };                      // m, from the wheels' bottom; <= 0 = the bike isn't in it
				double since{ -1.0 };                      // in it since then (a passage, for the log), < 0 = not in it
				float  deepest{ 0.0f }, kmhIn{ 0.0f }, kmhLeast{ 0.0f };
				double lookAt{ -1.0 };  // she was put off in deep water: then, once, whether she swims (log only)
				WaterSplash::State splash;                                // build 140
				int                wades{ 0 }, sprays{ 0 };  // ... shown since she was last out of the water (for the log)
				float              biggest{ 0.0f };
			} water;
			Injector injector;     // build 226: how much of her health went within the last seconds
			Pump     pump;         // build 227
			WaterLost::Bike lost;  // build 145: too deep in water to get on; when it's back by the cave near Red Rocket
			struct EngineWater  // build 142: water in the engine; not in Water, which is wiped at getting on
			{
				WaterEngine::Engine engine;
				bool                ready{ false };  // the wrecked look and the pieces are kept ready, it may break soon
				float               most{ 0.0f }, wore{ 0.0f };  // since it was last dry (for the log)
				double              since{ 0.0 };
			} engineWater;
			struct Heat  // build 232: how hot the engine is, and its ticking as it cools
			{
				EngineHeat::Engine engine;
				float  days{ -1.0f };      // the game's days passed, at the last frame
				float  ran{ 0.0f };        // s the engine has run since it was last off (for the log, as the rest)
				double lookAt{ 0.0 };      // when to look again whether the parked bike stands in water
				bool   inWater{ false }, told{ true }, failed{ false };
				int    ticks{ 0 }, heard{ 0 };
			} heat;
			DoorTrack::Track  track;  // build 177: where this ride has just been, for a door that takes her (LeaveBikeAtDoor)
			GetOffButton      getOff;  // Activate, held or clicked, gets her off (build 180: a file of its own)
			std::uint32_t     activations{ 0 }, holstered{ 0 };
			struct MountWait
			{
				bool   on{ false };
				double since{ 0.0 };
			} mountWait;  // build 89: her weapon going away before she gets on
			struct Mounting
			{
				const MountMove::Move* move{ nullptr };  // one of the three; nullptr = she isn't getting on
				int                    way{ -1 };        // which one (MountMove::Way)
				MountMove::Ground      ground{};
				float                  t{ 0.0f };
				float                  legShort{ 0.0f }, armShort{ 0.0f };
				int                    drawn{ 0 };
				// build 181, getting off: t runs from the movement's length down to 0
				bool                   off{ false };
				const char*            why{ "" };
				float                  rate{ 1.0f };
				float                  spotZ{ 0.0f };   // m: the ground where she'll stand
				bool                   looked{ false }, footDown{ false };
				Vec3                   foot;            // the ball of the foot that is on the ground already, in the bike's model
			} mount;  // build 179: getting on, seen as a movement (MountMove.h); build 181: and getting off
			struct Stood
			{
				int  frames{ 0 };  // still to look at
				Vec3 at[3];        // her hips and feet as the movement left them (units)
			} stood;  // build 181, for the log only
			Insert            insert;  // she's putting a core in
			FirstPersonRide   fp;      // build 79: riding seen through her own eyes
			// fusion core: the bike's own (present, charge) and the core node in the mesh
			struct Core
			{
				bool            present{ false };
				float           charge{ 0.0f };      // percent
				double          lastEmptySound{ -10.0 };
				float           lastThrottle{ 0.0f };
				RE::NiAVObject* root{ nullptr };
				RE::NiAVObject* node{ nullptr };
				bool            shown{ true };
				float           used{ 0.0f };        // percent drained since the last log
				float           hers{ 1.0f };        // build 207: how much of it she needs, by her perks (CoreDrain.h); for the log
			} core;
			double activatePressedAt{ -1.0 };
			// tyre dust: add-on particle nodes in the split mesh, shown by speed and surface
			struct DustPoints
			{
				RE::NiAVObject* root{ nullptr };
				RE::NiAVObject* node[4]{};   // rear puff, front puff, trail, dirt bits
				bool            found{ false };
				bool            on[4]{};
				double          surfaceAt{ 0.0 };
				bool            soft{ true };
				int             layer{ -1 };
				const RE::BGSMaterialType* material{ nullptr };  // what the game says the ground is made of
				float           landing{ 0.0f };
				std::uint32_t   onFrames[4]{};
				std::uint32_t   frames{ 0 };
				int             shownByGame{ 0 };  // times the game had switched them on
				// build 203: the big clouds beside the front tyre (0, 1) and a sliding rear tyre's dust (2, 3), src\Dust.h
				RE::NiAVObject* more[4]{};
				bool            moreOn[4]{};
				std::uint32_t   moreFrames[2]{};
				Dust::Clouds    clouds;
			} dust;
			// build 203, only for the log: what the dust costs
			struct DustCost
			{
				Dust::Cost    cost;
				bool          riding{ false };
				double        loggedAt{ 0.0 };
				std::uint32_t most{ 0 };      // particles in the whole scene, as far as the game had counted when asked
				float         share{ 1.0f };  // the least the game let every effect have, 1 = all of it (over 750 particles it is less)
			} dustCost;
			// build 73: smoke from a worn engine (UpdateSmoke); steady since build 245
			struct SmokePoints
			{
				RE::NiAVObject* root{ nullptr };
				RE::NiAVObject* node[2]{};  // the tail pipe's end (riding), beside the engine (parked)
				bool            found{ false };
				bool            on[2]{};
				float           thickLeft{ 0.0f };  // seconds of thick smoke left, from the moment the engine broke
				int             level{ -1 };        // what the log said last: 0 none, 1 worn, 2 just broken, 3 broken
				int             from{ -1 };
				std::uint32_t   onFrames{ 0 };
				std::uint32_t   frames{ 0 };
				int             byGame{ 0 };  // switched by the game, not by us
			} smoke;
			// build 76: the headlight (UpdateHeadlight)
			struct Lamp
			{
				RE::NiAVObject*                 root{ nullptr };
				RE::NiAVObject*                 glow[Headlight::kTypes]{};  // each type's glowing glass in that 3D
				bool                            found{ false };             // the 3D has the lamp (MC_Headlight)
				int                             want{ -1 };                 // the type it was last asked to light; -1 = none
				int                             lit{ -1 };                  // the type that is lit; -1 = none
				RE::NiPointer<RE::NiNode>       node;                       // while lit: MC_Headlight, which the light hangs on
				RE::NiPointer<RE::NiLight>      light;                      // while lit: the game's light
				RE::NiPointer<RE::NiAVObject>   shown;                      // while lit: the glow that is shown
				RE::NiRefObject*                scene{ nullptr };           // while lit: the scene's light (a BSLight); one reference is ours
				bool                            armed{ false };             // the button has been let go since she got on or it last switched
				double                          heldSince{ -1.0 };
				int                             shownByGame{ 0 };           // glows found showing that should be hidden
			} lamp;
			// build 188: the tail light, lit with the headlight, and the brake light (UpdateTail)
			struct Tail
			{
				RE::NiAVObject*               glow[2]{};         // the lens in that 3D: the tail light, and while braking
				bool                          found{ false };    // the 3D has both
				bool                          tried{ false };    // asked for in this ride: once, also if the game makes no light
				TailLight::Shine              shine{ TailLight::kDark };  // what is shown
				int                           brakes{ 0 }, dark{ 0 };     // how often the brake light came on in this ride, and with the headlight off, for the log
				RE::NiPointer<RE::NiNode>     node;              // while lit: MC_Taillight, which the light hangs on
				RE::NiPointer<RE::NiLight>    light;             // while lit: the game's light
				RE::NiPointer<RE::NiAVObject> shown;             // while lit: the glow that is shown
				RE::NiRefObject*              scene{ nullptr };  // while lit: the scene's light; one reference is ours
				TailLight::Pressed            brake;
			} tail;
			// build 189: the flame out of the nozzle at the tail's end (Flame.h)
			struct Jet
			{
				RE::NiAVObject*               root{ nullptr };           // the 3D the pieces were looked up in
				RE::NiAVObject*               piece[Flame::kColors][Flame::kShapes]{};  // build 192: of every colour
				bool                          found{ false };            // it has all of them
				int                           shownByGame{ 0 };          // pieces found showing that should be hidden
				Flame::Burner                 burner;
				Flame::Picture                picture;
				bool                          looking{ false };          // build 193: a colour is looked at in the Modify screen's list
				RE::NiPointer<RE::NiAVObject> shown;                     // the piece that is shown
				float                         turn{ -1.0f };             // as it was last put
				RE::NiPointer<RE::NiNode>     node;                      // while there is a light: MC_FlameLight, which it hangs on
				RE::NiPointer<RE::NiLight>    light;
				RE::NiRefObject*              scene{ nullptr };          // the scene's light; one reference is ours
				bool                          noLight{ false };          // the game made none: not asked again for this 3D
				float                         dark{ 0.0f };              // s the light has been at nothing
				struct Blip                                             // a pop's sounds: the first moment of each, then faded out
				{
					RE::BSSoundHandle h;
					bool              on{ false };
					float             left{ 0.0f };
					std::uint16_t     fadeMs{ 0 };
				} blip[6];
				RE::BSSoundHandle low;                    // the low flame's sound
				bool              lowOn{ false };
				RE::NiAVObject*   follow{ nullptr };      // the bike's model; null while lowOn: let go of, see LetSoundsGoOf
				int               lowDown{ -1 };          // last given to the game
				bool              soundFailed{ false };
				double            lowSince{ -1.0 };       // for the log
				float             lowMost{ 0.0f }, lowKmh{ 0.0f };
				int               lines{ 0 }, lights{ 0 };
			} jet;

			// build 198: the controller shakes with the bike (Rumble.h)
			struct Shake
			{
				Rumble::Shaker shaker;
				bool           pad{ false };  // the controller is what she is ridden with, not the keyboard: whichever was used last
				bool           on{ false };
				int            lines{ 0 };
			} shake;
			// build 211: the engine as those hear it who are after her (EngineNoise.h)
			struct Noise
			{
				EngineNoise::Maker maker;
				bool               pop{ false };  // one of the flame's pops began this frame
				int                last{ 0 };     // the rest for the log
				int                made[3]{};
				int                lines{ 0 }, who{ 0 };
				double             watched{ 0.0 };
				std::map<std::uint32_t, std::pair<int, std::uint32_t>> mood;  // by FormID: 0 calm, 1 looking, 2 fighting; and the FormID of whom they are after (build 212)
			} noise;
			// build 16 ride recorder
			double        mountedAt{ 0.0 };
			std::uint32_t recLastFrame{ 0xFFFFFFFF };  // render frame of the last sample (one per drawn frame)
			double        recLastT{ 0.0 };
			float         lastBrake{ 0.0f };
			bool          lastHandBrake{ false };  // build 202
			struct
			{
				double since{ -1.0 };  // it is held since then, < 0 = it isn't
				Vec3   from;
				float  kmh{ 0.0f }, slip{ 0.0f }, gas{ 0.0f }, dirt{ 0.0f };
				float  headed{ 0.0f }, turned{ 0.0f };
				int    frames{ 0 }, lines{ 0 }, times{ 0 };
			} handBrake;  // for the log
			// which hook runs the per-frame step, and how often each fires per rendered frame
			std::uint32_t lastRenderFrame{ 0xFFFFFFFF };
			float         lastFrameDt{ 0.0f };

			// split mesh parts (wheels, fork); looked up again whenever the bike's 3D changes
			struct Parts
			{
				RE::NiAVObject* root{ nullptr };
				RE::NiAVObject* fork{ nullptr };
				RE::NiAVObject* forkLower{ nullptr };
				RE::NiAVObject* frontWheel{ nullptr };
				RE::NiAVObject* rearWheel{ nullptr };
				RE::NiAVObject* stand{ nullptr };               // build 234: the side stand, if this mesh has one that moves
				RE::NiPoint3    forkLowerT, rearWheelT, forkT;  // where they are in the mesh (RestPlaces)
				bool            found{ false };
				float           spinF{ 0.0f }, spinR{ 0.0f };  // rad
				float           offF{ 0.0f }, offR{ 0.0f };    // m, visual suspension travel (+ = wheel up)
				float           steer{ 0.0f };                 // rad, the handlebars as drawn (+ = left)
				Vec3            lastPos;
				bool            havePos{ false };
				BikeLook::Files worn{ BikeLook::kNothingKnown };  // the material files this 3D was last given (build 167: none yet, it may be one kept through a load)
			} parts;
			// build 11: the bike's Havok body, made keyframed once for each new 3D or body (UpdateBodyMotion)
			struct BodyMotion
			{
				RE::NiAVObject* root{ nullptr };
				std::uint32_t   bodyId{ 0 };
				bool            handled{ false };
				bool            noCollisionLogged{ false };
				int             waitFrames{ 0 };  // frames between the 3D appearing and its body being in the physics world
			} bodyMotion;
			std::string   baseFormInfo;  // which base form the last spawn used (logged when it changes)

			// rider pose
			struct Pose
			{
				RE::NiAVObject*                                   actorRoot{ nullptr };
				std::array<RE::NiAVObject*, Rider::kBoneCount>    bones{};
				std::array<Between, Rider::kLTwist1>              between{};  // build 182
				bool                                              ok{ false };
				std::array<RE::NiTransform, Rider::kBoneCount>    anim{};     // last animation pose seen
				std::array<RE::NiTransform, Rider::kBoneCount>    written{};  // what we wrote last
				bool                                              haveWritten{ false };
				std::array<Rider::Xf, Rider::kBoneCount>          pose{};     // last solved riding pose (locals)
				bool                                              havePose{ false };
				std::uint32_t                                     applied[4]{}, overwritten[4]{}, offThread[4]{}, solved{ 0 };
				float rootGap{ 0.0f };      // actor 3D root vs its position (units, max per second)
				// glide diagnosis: where the grips were when the hands were last solved, and the fork then
				Rider::Xf solveFork{};
				Vec3      solveGrip[2]{};
				bool      haveGrip{ false };
				float     barGap{ 0.0f };   // how far the grips moved after the last solve, before the frame was drawn (max per second)
				std::array<Vec3, 7> onBike{};      // build 21: where the last pose pass put hips, hands, feet, fingertips (bike frame)
				std::array<bool, 7> onBikeHave{};
				bool      haveOnBike{ false };
				float     drawnGap[4]{};    // how far from that they were drawn: hips, hands, feet, fingertips (max per second)
				// build 78, reads only: the Pip-Boy on her left wrist, which Arli saw shake a little (WatchPipBoy). Its bone in the bone tree,
				// and its screen's last two drawn places in four frames: her forearm (by the model, and by the bone alone), her hand, the bike
				RE::BSFlattenedBoneTree::FlattenedBone* pipBone{ nullptr };
				const void*                             pipModel{ nullptr };  // the model under the bone, as last logged
				Vec3                                    pipPrev[4][2]{};
				int                                     pipFrames{ 0 };       // drawn frames in a row measured, up to 2 (0 = start again)
				int                                     pipSeen{ 0 };         // frames measured this second
				float                                   pipStep[4]{}, pipBack[4]{};  // per second: largest step, largest step undone by the next
				char      seq[24]{}, lastSeq[24]{};
				int       seqN{ 0 };
				float speedLean{ 0.0f };
				float along{ 0.0f }, maxAlong{ 0.0f };  // build 205: how far she goes along with the bike for her hands, and the most this second
				float                                             armShort[2]{}, legShort[2]{};
				float                                             lastArmShort[2]{}, lastLegShort[2]{};  // the last solve (ride recorder)
				double                                            lastLog{ 0.0 };
				bool                                              rootChecked{ false };
				bool                                              fingers{ false };
				std::array<RE::BSFlattenedBoneTree::FlattenedBone*, Rider::kBoneCount> flat{};  // the fingers and upper arm twists: their entry in the flattened bone tree (see PoseLocal)
				struct Toe
				{
					RE::NiAVObject*                         node{ nullptr };
					RE::BSFlattenedBoneTree::FlattenedBone* flat{ nullptr };
					RE::NiTransform                         anim, written;
					bool                                    haveWritten{ false };
				} toes[2];  // build 179: her toe joints, left and right, written only while she gets on
				float headYaw{ 0.0f };
				int   restMode{ -1 };
				float fingerGap[2]{};  // finger root to hand distance seen at the next update (units; ~2-9 = attached)  // rest table as stored (0) or transposed (1); -1 = not decided yet
				RE::NiAVObject*                                   camBones[2]{};
				float                                             camAnimZ[2]{}, camWrittenZ[2]{};
				bool                                              camWritten[2]{};
				float                                             camDelta{ 0.0f };  // units the camera bones were lowered
				// secondary motion (springs, updated once a frame)
				float lean{ 0.0f }, leanV{ 0.0f };      // extra forward lean (deg) from acceleration/braking
				float lift{ 0.0f }, liftV{ 0.0f };      // rider's vertical lag behind the bike (m)
				float roll{ 0.0f }, rollV{ 0.0f };      // upper body roll (rad) about the bike's heading
				float rollPitch{ 0.0f };                // upper body's forward tilt share from the bike's pitch
				float prevFwdSpeed{ 0.0f }, prevVz{ 0.0f }, accel{ 0.0f }, accelZ{ 0.0f };
				bool  motionInit{ false };
				Rider::LookBack lookBack;               // build 77: over which shoulder she looks while the bike rolls backwards
				float torsoYaw{ 0.0f };                 // the upper body turned with it (deg, + = left), smoothed like headYaw
				float maxLean{ 0.0f }, maxLift{ 0.0f };
			} pose;

			// riding camera
			struct Cam
			{
				bool         active{ false };      // set up for this ride
				Vec3         pivot{};
				float        collDist{ -1.0f };
				float        zoom0{ 0.0f };
				Vec3         rootBefore{}, stateT{};   // camera root before our write, state translation after the game's update
				float        rendered{ -1.0f };        // camera root at the next update vs what we wrote (m)
				float        maxRendered{ 0.0f };
				bool         rootHasParent{ false };
				std::uint32_t rootWrites{ 0 };
				bool         stateRan{ false };        // build 23: the game updated the third-person camera in this player update, while riding
				float        step{ 0.0f }, maxStep{ 0.0f };  // m the camera moved once the bike had moved
				double       lastCompute{ -1.0 };
				Vec3         pos{};
				bool         havePos{ false };
				float        pitchSet{ 0.0f };
				std::uint32_t updates{ 0 }, gets{ 0 };
				float        gameDiff{ 0.0f }, lastDist{ 0.0f }, lastFwdZ{ 0.0f }, lastZoom{ 0.0f };
				bool         hit{ false };
				std::string  hitWhat;
				int          hitLayer{ -1 };
				float        hitDist{ 0.0f };
				std::uint32_t firstPersonBlocks{ 0 };
				std::uint32_t hiddenFade{ 0 }, hiddenCulled{ 0 }, into1st{ 0 }, noFreeRotation{ 0 };
				int           noFreeRotationWeapon{ 0 };  // build 97: her weapon state when the game last had free rotation off
				std::uint32_t culledAgain{ 0 }, into1stLeft{ 0 };  // build 98: still culled at the next update; flag left on a view no longer in use
				std::uint32_t fadedRoot{ 0 };                      // build 99: frames her root's fade was below full
				bool          culledLast{ false };
				double       lastLog{ 0.0 };
				// build 247: the riding camera's Follow and Steer (RideCamera.h)
				RideCamera::Follow follow;
				RideCamera::Steer  steer;
				bool          compass{ false };        // the game's look is a direction in the world, as with her weapon away
				bool          hasLeft{ false };        // leftX and leftPitch are the last update's
				float         leftX{ 0.0f }, leftPitch{ 0.0f };  // the look as it was left: what has changed since, she did
				float         turned{ 0.0f }, beside{ 0.0f };  // for the log: rad the view was turned by itself, rad the nose points beside the view
				std::uint32_t lookedFrames{ 0 }, steered{ 0 }, notCompass{ 0 };
			} cam;
			std::thread::id mainThread;

			// engine sound
			RE::BSSoundHandle snd;
			bool              sndActive{ false };
			float             sndPitch{ 0.0f };
			float             sndSpinDown{ -1.0f };  // < 0: not spinning down
			RE::NiAVObject*   sndFollow{ nullptr };
			bool              sndFailed{ false };
			bool              crashHeard{ false };  // the crash going on has had its sound
			TyreWear::Ride    tread;                // build 216: what this ride did to the wheels, for the log
			float             sndLoad{ 0.0f };       // 0 idling .. 1 flat out (loudness)
			float             sndSentPitch{ 0.0f };  // last values given to the game (only sent when they change)
			int               sndSentAtt{ -1 };
			double            sndLetGoAt{ 0.0 };     // build 116: when it let go of the old bike's model (sndFollow null while active)
			bool              sndFree{ false };      // build 118: the engine freed in the air (no tyre on the ground holds it)
			float             sndAir{ 0.0f };        // build 118: how long the wheels have been off the ground while it's free
			float             sndLanding{ 0.0f };    // build 118: s left of being pulled back to the road's revs after landing
			float             rollSec{ 0.0f }, rollKmh{ 0.0f }, rollPitch{ 0.0f }, rollLeast{ 0.0f };  // build 190, for the log: braking with the throttle open
			int               rollLines{ 0 };
			struct
			{
				std::uint8_t left{ 0 }, right{ 0 };  // 0..255
				float        stick{ 0.0f };          // 0..1, past the dead zone
			} padMost;  // build 191, for the log: how far the triggers and the stick got on this ride
			float             tailMost{ 0.0f };      // build 121: the tail out this time (deg, signed), 0 = in line
			float             tailKmh{ 0.0f }, tailSpin{ 0.0f };
			bool              tailDirt{ false };
			double            tailSince{ 0.0 };
			double            sndCheckAt{ 0.0 };     // build 116: a look at it 1 s after it was handed over to a new bike (0: none due)
			struct TyreSound
			{
				RE::BSSoundHandle h;
				bool              playing{ false };
				bool              skid{ false };  // started (or carried on) by a skid: ends with it. Otherwise a landing, plays out
				bool              dirt{ false };
				float             age{ 0.0f };
				float             off{ 0.0f };    // s since the tyres last skidded
				float             level{ 0.0f };  // 0..1, how hard
				int               sentAtt{ -1 };
				float             air{ 0.0f };    // s in the air so far
				float             fall{ 0.0f };   // m/s downwards just before touching down
				bool              chirp{ false }; // build 118: a landing chirp: fades out after [Sound] LandingChirpSec
				bool              failed{ false };
			} tyre;
			struct WaterSound  // build 141: riding through water, both loops (0 the stream, 1 the churn); not in Water, which is wiped at getting on
			{
				RE::BSSoundHandle    h[2];
				bool                 active{ false }, failed{ false };
				int                  sentAtt[2]{ -1, -1 };  // last values given to the game
				float                sentRate{ 0.0f };
				RE::NiAVObject*      follow{ nullptr };  // the bike's model; null while active: let go of, see LetSoundsGoOf
				float                silent{ 0.0f };     // s both have been silent
				float                played{ 0.0f };     // s
				WaterSplash::Hearing hearing;
			} waterSound;
			float             lastThrottle{ 0.0f };
			float             lastSteer{ 0.0f };
			// crosshair
			bool              crosshairHidden{ false };
			double            handsFreeSince{ -1.0 };  // build 154: on the bike, nothing in her hands but the grips, since
			// build 37: the CORE meter in the HUD, as last drawn
			struct CoreMeter
			{
				bool          shown{ false };
				float         percent{ -1.0f };
				std::uint32_t spare{ 0 };
				float         alpha{ 1.0f };
				double        countedAt{ -1.0 };   // when the spare cores were last counted
				double        blinkSince{ -1.0 };  // nearly empty since
			} meter;
			std::uint32_t skippedDouble{ 0 };
			int           actorCalls{ 0 };
			char          ranIn{ '-' };

			double lastFrameTime{ 0.0 };
			double lastLogTime{ 0.0 };
			double lastPendingCheck{ 0.0 };
			bool   waitingFor3D{ false };
			double waitStart{ 0.0 };
			std::uint32_t noCollisionRef{ 0 };  // ref whose collision is switched off while riding
			std::uint32_t noCollisionBody{ 0xFFFFFFFF };  // and its body (build 17: the same ref can get a new body)
			std::uint32_t savedFilter{ 0 };
			Vec3   lastSeat{};                  // where the player was last placed
			bool   lastSeatValid{ false };
			float  maxDrift{ 0.0f };            // m the game moved the player away from the seat between our placements
			double replaceStart{ 0.0 };
			double nextMoveTry{ 0.0 };     // cell moves that did not take are retried after a pause
			double no3DSince{ 0.0 };       // while riding: when the crate's 3D went missing (0 = it has 3D)
			int    respawns{ 0 };
			std::uint32_t cellMoves{ 0 };
			int    lastInputBits{ -1 };

			// render
			bool calibrated{ false };
			int  eulerConv{ -1 };
			Vec3 lastAngles{};
			int  activeMethod{ -1 };
			int  renderLogFrames{ 0 };

			// ray statistics for the once-per-second log
			std::uint32_t rayHitsByLayer[64]{};
			std::uint32_t rayMisses{ 0 };
			std::uint32_t rayTriggersPassed{ 0 };  // build 87: rays let through trigger volumes and sensors this second
			std::uint64_t rayTriggerLayers{ 0 };   // and on which layers
			struct
			{
				std::uint32_t queries{ 0 }, found{ 0 }, odd{ 0 };  // this second; odd = the answer isn't where it should be
				double        time{ 0.0 }, worst{ 0.0 };           // s
				float         nearest{ 1e9f };                     // m, of this frame's answers, and what it was
				int           layer{ -1 };
				std::uint32_t ref{ 0 }, base{ 0 };
				Vec3          at{};
				double        lastBump{ 0.0 };
				int           bumpsLogged{ 0 };
			} solid;
			// build 157: who is near the bike this frame and can be hit (Ram.h), and who was hit a moment ago. Nothing of it is saved
			struct
			{
				struct One
				{
					RE::ActorHandle who;
					Ram::Who        is;
					Ram::What       what{ Ram::What::kNothing };
					Ram::Box        box;
				};
				std::vector<One>                                near;
				std::vector<std::pair<RE::ActorHandle, double>> lately;  // and until when it isn't hit again
			} ram;
			// build 160: her foot on the ground at a stop (FootDown.h). Nothing of it is saved
			struct
			{
				FootDown::Stand foot;
				FootDown::Spot  saw[2];            // what was on the ground on each side when last looked at (log)
				bool            stepped{ false };  // the physics has run with her on: parked it stands on slopes it rolls down with her
				bool            have{ false };
				Vec3            at, up{ 0, 0, 1 };  // the spot and the ground's normal there, in the bike's model space (units)
				Vec3            spot;               // build 165: where the front of that foot stands, in the world (m), from when it's down until it lets go
				double          since{ 0.0 };
				bool            said{ false };
			} stand;
			struct Parked
			{
				SideStand::Stand stand;
				Vec3             at;             // where the bike was in the last frame (m)
				bool             known{ false };
			} parked;  // build 234: on its side stand (SideStand.h)
			// build 158: who rides behind her (Passenger.h). Nothing of it is saved, and nothing is set on them
			struct
			{
				RE::ActorHandle who;
				bool            on{ false };  // sitting there; false = the game has been asked to leave them alone, from its next frame on
				double          since{ 0.0 }, nextLook{ 0.0 }, notBefore{ 0.0 }, nextCell{ 0.0 };
				RE::NiAVObject* root{ nullptr };
				std::array<RE::NiAVObject*, Rider::kBoneCount>                         bones{};
				std::array<Between, Rider::kLTwist1>                                   between{};  // as Pose::between
				std::array<RE::BSFlattenedBoneTree::FlattenedBone*, Rider::kBoneCount> flat{};  // as Pose::flat
				std::array<RE::NiTransform, Rider::kBoneCount>                         was{};   // how they stood as they got on
				RE::NiPoint3    at{};  // where they were put last
				int             cells{ 0 };
				std::uint32_t   frames{ 0 };
				float           drift{ 0.0f }, armShort{ 0.0f }, legShort{ 0.0f };  // the most of this ride (units)
				std::string     said;         // why someone near didn't get on, as last logged
				std::uint32_t   noBody{ 0 };  // who can't sit there (another body), not asked again
			} passenger;
			// build 238: who travels with her, out of every fight while she rides (StayOut.h)
			struct Company
			{
				struct One
				{
					std::string      name;
					StayOut::KeepsUp keeps;
					double           stopped{ 0.0 }, next{ 0.0 };
					bool             told{ false }, isDown{ false }, down{ false };
				};
				bool                         on{ false };
				double                       next{ 0.0 };
				int                          lines{ 0 };
				std::map<std::uint32_t, One> who;  // by FormID, this ride
			} company;
			bool          hudOn{ false };
			std::uint32_t hudFloor{ 0 }, hudSweep{ 0 }, hudLift{ 0 }, hudWall{ 0 };  // totals since the readout was turned on
			double        lastHudTime{ 0.0 };

			// hook rate measurement
			std::uint32_t hookCalls{ 0 };
			double        hookWindowStart{ 0.0 };
			std::uint32_t hookCallsLastSecond{ 0 };
		};

		// Build 231: made once and never destroyed. What it holds of the game's (her first-person body while the handlebar's copy hangs on it, lights, the layer
		// that switches controls off) was let go as Windows closed the process, after the game had taken itself down: quitting while riding in first person
		// ended in "pure virtual function call" (CRASHES.md crash 8). Up to 230: static State s.
		State& S()
		{
			static State& s = *new State;
			return s;
		}

		Settings& Cfg()
		{
			auto& cfg = GetSettings();
			if (!S().settingsLoaded) {
				cfg.Load();
				S().settingsLoaded = true;
				cfg.LogValues();
			}
			return cfg;
		}

		// build 12c crash logging: one line into the log (flushed), and a line about our own state
		void CrashLogLine(const char* a_line)
		{
			REX::ERROR("{}", a_line);
		}

		void CrashLogState()
		{
			const auto& s = S();
			REX::ERROR("  plugin state: riding {}, waiting for the bike's 3D {}, last per-frame step ran in '{}', bike ref {}, old bike ref {}",
				s.riding, s.waitingFor3D, s.ranIn, static_cast<bool>(s.crate) ? "set" : "none", static_cast<bool>(s.oldCrate) ? "set" : "none");
		}

		void InstallCrashLog()
		{
			if (Cfg().crashLog) {
				CrashLog::Install(&CrashLogLine, &CrashLogState);
			}
		}

		// build 16 ride recorder: settings, and the model points written at the top of each file
		void ConfigureRecorder()
		{
			const auto&      c = Cfg();
			Recorder::Config rc;
			rc.enabled = c.recEnabled;
			rc.keySec = c.recKeySec;
			rc.autoSave = c.recAutoSave;
			rc.jumpUnits = c.recJumpUnits;
			rc.beforeSec = c.recBeforeSec;
			rc.afterSec = c.recAfterSec;
			rc.maxAuto = c.recMaxAuto;
			rc.gapSec = c.recGapSec;
			rc.header = std::format(
				"# seat (PelvisModel) {:.2f}, {:.2f}, {:.2f}; left peg (LeftPegModel) {:.2f}, {:.2f}, {:.2f}; left grip (LeftGripModel, turns with the fork) {:.2f}, {:.2f}, {:.2f}; right side = x negated\n"
				"# jump = largest move of pelvis, chest, head, hands or feet relative to the bike since the previous frame (automatic save above {} units)\n"
				"# points = where the frame update (F) and the pose (0 after-anim, 3 after bike; 2 post-anim up to build 100) ran in that frame; changed_after_write = posed bones that no longer held what the pose wrote when the frame was drawn\n"
				"# got_off = 1: the 2 s after she got off (build 79b): she stands beside the bike as the game has her (weight 0); cc_state 0 = on the ground, 2 = in the air\n",
				c.pelvisModel[0], c.pelvisModel[1], c.pelvisModel[2], c.pegModel[0], c.pegModel[1], c.pegModel[2], c.gripModel[0], c.gripModel[1], c.gripModel[2],
				c.recJumpUnits);
			Recorder::Configure(rc);
		}

		RE::NiPoint3 ToGame(const Vec3& a_m) { return { a_m.x * kUnitsPerMetre, a_m.y * kUnitsPerMetre, a_m.z * kUnitsPerMetre }; }
		Vec3         ToMetres(const RE::NiPoint3& a_u) { return { a_u.x / kUnitsPerMetre, a_u.y / kUnitsPerMetre, a_u.z / kUnitsPerMetre }; }
		Vec3         FromNi(const RE::NiPoint3& a_p) { return { a_p.x, a_p.y, a_p.z }; }

		Mat3 FromNi(const RE::NiMatrix3& a_m)
		{
			Mat3 r;
			for (int i = 0; i < 3; ++i) {
				r.m[i][0] = a_m.entry[i].x;
				r.m[i][1] = a_m.entry[i].y;
				r.m[i][2] = a_m.entry[i].z;
			}
			return r;
		}

		RE::NiMatrix3 ToNi(const Mat3& a_m)
		{
			RE::NiMatrix3 r;
			for (int i = 0; i < 3; ++i) {
				r.entry[i].x = a_m.m[i][0];
				r.entry[i].y = a_m.m[i][1];
				r.entry[i].z = a_m.m[i][2];
				r.entry[i].w = 0.0f;
			}
			return r;
		}

		float WrapAngle(float a) { return std::remainder(a, 6.28318530718f); }

		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

		RE::TESObjectREFR* CrateRef()
		{
			if (!S().crate) {
				return nullptr;
			}
			auto ptr = S().crate.get();
			const auto ref = ptr.get();
			if (ref && (ref->IsDeleted() || ref->IsDisabled())) {
				return nullptr;
			}
			return ref;
		}

		// world/interior a cell belongs to
		void CellSpace(const RE::TESObjectCELL* a_cell, std::uint32_t& a_world, std::uint32_t& a_interior)
		{
			a_world = a_interior = 0;
			if (!a_cell) {
				return;
			}
			if (a_cell->IsInterior()) {
				a_interior = a_cell->GetFormID();
			} else if (a_cell->worldSpace) {
				a_world = a_cell->worldSpace->GetFormID();
			}
		}

		// world/interior the player is in
		void PlayerSpace(std::uint32_t& a_world, std::uint32_t& a_interior)
		{
			CellSpace(Player() ? Player()->GetParentCell() : nullptr, a_world, a_interior);
		}

		// ------------------------------------------------------------------ rays

		struct CastResult
		{
			Moto::RayHit hit;
			int          layerUsed{ -1 };
			int          layerHit{ -1 };
			const char*  what{ "none" };
			const RE::BGSMaterialType* material{ nullptr };  // only when asked for
		};

		// What the surface under a hit is made of, found the way the game does it for footsteps and bullet
		// hits: the collision shape and the triangle that was hit give a material number (the landscape's
		// painted textures are in its collision as well); the landscape without one is asked for the
		// texture painted at that point. The number gives the MATT record. Read-only, main thread.
		const RE::BGSMaterialType* HitMaterial(RE::bhkPickData& a_pick, const RE::NiPoint3& a_point, int a_layer)
		{
			const auto body = a_pick.GetBody();
			if (!body || !body->m_shape) {
				return nullptr;
			}
			using number_t = std::uint32_t(const RE::hknpShape*, std::uint32_t);
			using painted_t = std::uint32_t(RE::TES*, const RE::NiPoint3*);
			using record_t = RE::BGSMaterialType*(std::uint32_t);
			static REL::Relocation<number_t> number{ REL::ID(2278083) };
			static REL::Relocation<painted_t> painted{ REL::ID(2192077) };
			static REL::Relocation<record_t> record{ REL::ID(2203310) };
			auto id = number(body->m_shape, a_pick.result.hitBodyInfo.shapeKey.storage);
			if (const auto tes = RE::TES::GetSingleton(); !id && tes && a_layer == 17) {
				id = painted(tes, &a_point);
			}
			return id ? record(id) : nullptr;
		}

		// Loose ground (dust, dirt sounds) or solid (tyres squeal)?
		bool LooseGround(const RE::BGSMaterialType* a_material, int a_layer)
		{
			constexpr std::uint32_t kDirt = 0x12F38;  // parent of grass, gravel, mud, sand, leaves and snow
			constexpr std::uint32_t kStone = 0x12F34, kStoneBroken = 0x12F35, kStoneBrokenStairs = 0x70343, kConcrete = 0x55F39;
			const bool landscape = a_layer == 17 || a_layer == 13;
			if (!a_material) {
				return landscape;
			}
			if (landscape) {  // asphalt and cobblestone are concrete here; brick and metal are painted rubble
				return a_material->GetFormID() != kConcrete && a_material->GetFormID() != kStone;
			}
			for (auto m = a_material; m; m = m->parentType) {
				if (const auto id = m->GetFormID(); id == kDirt || id == kStoneBroken || id == kStoneBrokenStairs) {
					return true;
				}
			}
			return false;
		}

		const char* MaterialName(const RE::BGSMaterialType* a_material)
		{
			return a_material && !a_material->materialName.empty() ? a_material->materialName.c_str() : "unknown";
		}

		// Build 139: the rays go through water to the bottom. Its surface is a layer of its own (11, L_WATER), which the rays met as
		// solid ground: up to build 138 the bike rode on lakes like on a street. How deep the water is, WaterAt tells. (The riding
		// camera's rays have their own list of layers.)
		constexpr int           kWaterLayer = 11;
		constexpr std::uint64_t kAllButWater = ~(1ull << kWaterLayer);

		// Ray from a_from to a_to (metres) with one ray layer. Skips the crate and
		// actors by re-casting just past them (the default collector only reports the closest hit).
		CastResult CastRayLayer(const Vec3& a_from, const Vec3& a_to, int a_layer, std::uint64_t a_allowLayers = kAllButWater, bool a_material = false)
		{
			CastResult out;
			out.layerUsed = a_layer;
			const auto cell = Player() ? Player()->GetParentCell() : nullptr;
			if (!cell) {
				return out;
			}
			const auto crate = CrateRef();

			const Vec3 dir = (a_to - a_from).Normalized();
			Vec3       start = a_from;
			for (int iter = 0; iter < 8; ++iter) {
				if (VMath::Dot(a_to - start, dir) <= 0.001f) {
					return out;
				}

				RE::bhkPickData pick;
				if (a_layer >= 0) {
					pick.castQuery.m_filterData.m_collisionFilterInfo = static_cast<std::uint32_t>(a_layer);
				}
				pick.SetStartEnd(ToGame(start), ToGame(a_to));  // game units (scaled by 0.0142875 inside)
				RE::NiAVObject* obj = cell->Pick(pick);
				if (!pick.HasHit()) {
					return out;
				}

				const float        frac = pick.GetHitFraction();
				const Vec3         point = start + (a_to - start) * frac;
				RE::TESObjectREFR* ref = obj ? RE::TESObjectREFR::FindReferenceFor3D(obj) : nullptr;

				const auto old = S().oldCrate ? S().oldCrate.get().get() : nullptr;
				const auto repaired = S().repair.old ? S().repair.old.get().get() : nullptr;  // build 129: the one she kneels at
				const bool isSelf = ref && ((crate && ref == crate) || (old && ref == old) || (repaired && ref == repaired));
				const bool isActor = ref && ref->GetFormType() == RE::ENUM_FORM_ID::kACHR;
				// the game's own camera sphere (layer 36) sits right behind the rider: never an obstacle
				const int  hitLayer = static_cast<int>(pick.result.hitBodyInfo.shapeCollisionFilterInfo.storage.filter & 0x7F);
				const bool isCamera = hitLayer == 36;
				// build 87: nor are trigger volumes and sensors, which a person walks through (Fallout4.esm's collision layers flagged
				// trigger volume or sensor that layer 30, the character controller's, collides with: L_TRIGGER 12, L_CLOUDTRAP 16,
				// L_ACTORZONE 22, L_GASTRAP 24, L_SPELLEXPLOSION 45, L_LIVING_AND_DEAD_ACTORS 52, L_TRAP_TRIGGER 54). The rays use
				// layer 30, which touches them so that walking into one sets it off; the game's own ground picks (42, 40, 41, 39)
				// don't. In build 86 Test 1 the bike came down onto the top of a random encounter's trigger box and rode on it, 10 m up
				constexpr std::uint64_t kTriggerLayers = (1ull << 12) | (1ull << 16) | (1ull << 22) | (1ull << 24) | (1ull << 45) | (1ull << 52) | (1ull << 54);
				const bool              isTrigger = hitLayer < 64 && (kTriggerLayers & (1ull << hitLayer));
				const bool              notAllowed = hitLayer < 64 && !(a_allowLayers & (1ull << hitLayer));
				if (isTrigger) {
					++S().rayTriggersPassed;  // for the once-a-second log
					S().rayTriggerLayers |= 1ull << hitLayer;
				}
				if (isSelf || isActor || isCamera || isTrigger || notAllowed) {
					start = point + dir * 0.02f;
					continue;
				}

				const auto& n = pick.result.normal;
				out.hit.hit = true;
				out.hit.point = point;
				out.hit.distance = (point - a_from).Length();
				out.hit.normal = Vec3{ n[0], n[1], n[2] }.Normalized();
				if (out.hit.normal.Length() < 0.5f) {
					out.hit.normal = { 0, 0, 1 };
				}
				out.layerHit = static_cast<int>(pick.result.hitBodyInfo.shapeCollisionFilterInfo.storage.filter & 0x7F);
				out.what = ref ? "reference" : (obj ? "3D without ref" : "no 3D (terrain?)");
				if (a_material) {
					out.material = HitMaterial(pick, ToGame(point), out.layerHit);
				}
				return out;
			}
			return out;
		}

		// preferred layer first, then one backup layer. (The phase 2 log showed the other
		// layers never found anything the character-controller layer missed, and trying all
		// seven on every miss cost up to 6 ms a frame while airborne.)
		CastResult CastRay(const Vec3& a_from, const Vec3& a_to, bool a_material = false)
		{
			auto&     s = S();
			auto      r = CastRayLayer(a_from, a_to, s.rayLayer, kAllButWater, a_material);
			const int backup = s.rayLayer == 30 ? 41 : 30;
			if (!r.hit.hit) {
				r = CastRayLayer(a_from, a_to, backup, kAllButWater, a_material);
			}
			if (r.hit.hit) {
				++s.rayHitsByLayer[r.layerUsed & 63];
			} else {
				++s.rayMisses;
			}
			return r;
		}

		// ------------------------------------------------------------------ water (build 139)

		// The water's surface at a spot (metres, world z; DriveInput::kDry = there is none), as the game works it out for everybody in
		// each frame (C648A0 asks 4CAE50, ID 2200268: the cell's own water, else its worldspace's, and water placed as an object).
		// Placed water (ponds, pools) counts only for a spot that is in it, so a_at has to be low down: the wheels' bottom, her feet.
		float WaterAt(const Vec3& a_at, RE::TESObjectCELL* a_cell = nullptr)
		{
			using func_t = bool (*)(RE::TESObjectCELL*, const RE::NiPoint3*, float*, std::uint32_t*);
			static REL::Relocation<func_t> func{ REL::ID(2200268) };
			const auto cell = a_cell ? a_cell : Player() ? Player()->GetParentCell() : nullptr;
			if (!cell) {
				return Moto::DriveInput::kDry;
			}
			const RE::NiPoint3 at = ToGame(a_at);
			float              z = -std::numeric_limits<float>::max();
			func(cell, &at, &z, nullptr);
			return z > -1.0e8f && z < 1.0e8f ? z / kUnitsPerMetre : Moto::DriveInput::kDry;
		}

		// the bottom of the bike's wheels, a little above where they stand (so it is in placed water as soon as they are)
		Vec3 WheelsBottom()
		{
			const auto& v = S().vehicle;
			return v.State().pos - Vec3{ 0, 0, v.StandingHeight() - 0.05f };
		}

		// build 140: where its two wheels end at the bottom (0 front, 1 rear), how deep each is in the water and how fast it goes through it
		void WheelsInWater(Vec3 (&a_at)[2], WaterSplash::Wheel (&a_wheels)[2])
		{
			const auto& v = S().vehicle;
			const Vec3  vel = v.Velocity();
			const float flat = std::hypot(vel.x, vel.y);
			for (int i = 0; i < 2; ++i) {
				a_at[i] = v.WheelBottom(i ? v.NumWheels() - 1 : 0);
				a_wheels[i] = { S().water.surface - a_at[i].z, i ? std::max(flat, v.WheelSpin()) : flat };
			}
		}

		// how deep the bike is in water right now, also while it's parked
		float BikeDepth()
		{
			const auto ref = CrateRef();
			return S().vehicle.DepthUnder(WaterAt(WheelsBottom(), ref ? ref->GetParentCell() : nullptr));
		}

		// Her height as the game measures it, and how much of it the water has to reach above her feet for the game to have her swim
		// (C648A0: fShouldersUnderwaterThreshold, 0.7, so about 1.3 m; from 0.875, her neck, she's under).
		float HerHeight()
		{
			using func_t = float (*)(RE::Actor*);
			static REL::Relocation<func_t> func{ REL::ID(2229853) };
			const float h = Player() ? func(Player()) / kUnitsPerMetre : 0.0f;
			return h > 0.5f && h < 4.0f ? h : 1.83f;
		}
		float SwimsFrom()
		{
			static REL::Relocation<RE::Setting*> from{ REL::ID(588766) };
			return from->GetKey() == "fShouldersUnderwaterThreshold" ? std::clamp(from->GetFloat(), 0.3f, 0.8f) : 0.7f;
		}
		constexpr float kDeeper = 0.08f;  // she's put in this much of her height deeper than that, so she swims at once, her head out

		void TellTooDeep() { RE::SendHUDMessage::ShowHUDMessage("The water is too deep for the motorcycle", nullptr, false, false); }

		int ResolveRayLayer()
		{
			auto& cfg = Cfg();
			if (cfg.rayLayer >= 0) {
				REX::INFO("ray layer {} (from ini)", cfg.rayLayer);
				return cfg.rayLayer;
			}

			const Vec3 feet = ToMetres(Player()->data.location);
			const Vec3 from = feet + Vec3{ 0, 0, 0.5f };
			const Vec3 to = feet - Vec3{ 0, 0, 5.0f };

			int chosen = -1;
			for (const int layer : kLayerCandidates) {
				const auto r = CastRayLayer(from, to, layer);
				REX::INFO("ray layer probe {:2}: {} dist {:.2f} m, hit layer {}, normal ({:.2f}, {:.2f}, {:.2f}), {}",
					layer, r.hit.hit ? "HIT " : "miss", r.hit.distance, r.layerHit,
					r.hit.normal.x, r.hit.normal.y, r.hit.normal.z, r.what);
				if (chosen < 0 && r.hit.hit && r.hit.distance > 0.2f && r.hit.distance < 1.5f) {
					chosen = layer;
				}
			}
			if (chosen < 0) {
				chosen = kLayerCandidates[0];
				REX::WARN("ray layer probe found no ground under the player; preferring layer {}", chosen);
			} else {
				REX::INFO("ray layer {} preferred (others are tried when it misses)", chosen);
			}
			return chosen;
		}

		Moto::RayFn MakeRayFn()
		{
			return [](const Vec3& a_from, const Vec3& a_to) {
				return CastRay(a_from, a_to).hit;
			};
		}

		// What is solid around a sphere: the nearest point of every surface it touches, from the game's own query for what
		// an explosion or a blow reaches. Rays only see along their line, so a post between two of them would be missed.
		// The query takes the physics world's lock itself. Read-only, main thread.
		int NearSolids(const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max)
		{
			// what stops a walking person, except people, small loose things and the ramps laid over stairs
			constexpr auto kSolid = [](auto... a_layer) { return ((1ull << a_layer) | ...); }(
				1,    // static
				2,    // doors, lifts and other moving parts
				3,    // fences, glass
				9,    // trees
				10,   // props
				13,   // terrain
				17,   // landscape
				20,   // large debris
				26,   // thin fences, railings
				27,   // invisible walls
				28,   // moving thin parts
				29,   // large clutter
				35);  // collision boxes

			constexpr int kRoom = 64;
			struct alignas(16) Collector  // hknpAllHitsCollector with more room
			{
				std::uintptr_t           vtbl;
				std::int32_t             hints{ 0 };
				alignas(16) float        furthest[4]{};  // set by the query (Reset)
				RE::hknpCollisionResult* hits;
				std::int32_t             count{ 0 };
				std::uint32_t            capacity{ 0x80000000u | kRoom };  // high bit: the room below, not the heap
				alignas(16) std::byte    room[kRoom * sizeof(RE::hknpCollisionResult)];
			};
			static_assert(offsetof(Collector, furthest) == 0x10 && offsetof(Collector, hits) == 0x20 && offsetof(Collector, count) == 0x28 && offsetof(Collector, room) == 0x30);
			using query_t = void(RE::bhkWorldM*, const RE::NiPoint3A*, float, Collector*, std::uint64_t);
			static REL::Relocation<query_t>       query{ REL::ID(2278292) };
			static REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::hknpAllHitsCollector[0] };

			auto&      s = S();
			const auto cell = Player() ? Player()->GetParentCell() : nullptr;
			const auto world = cell ? cell->GetbhkWorld() : nullptr;
			const auto havok = world ? *reinterpret_cast<RE::hknpBSWorld**>(reinterpret_cast<std::byte*>(world) + 0x60) : nullptr;
			if (!havok) {
				return 0;
			}

			const double started = Platform::NowSeconds();
			Collector    found;
			found.vtbl = vtbl.address();
			found.hits = reinterpret_cast<RE::hknpCollisionResult*>(found.room);
			const auto          spot = ToGame(a_centre);
			const RE::NiPoint3A centre{ spot.x, spot.y, spot.z };  // build 219: 1.10.163 reads it in one piece (movaps at 1DA5C04), which needs it on a 16-byte boundary: it crashed as she got on
			query(world, &centre, a_radius * kUnitsPerMetre, &found, kSolid);

			constexpr float kHavok = 0.0142875f;  // havok units per game unit
			const auto      crate = CrateRef();
			const auto      old = S().oldCrate ? S().oldCrate.get().get() : nullptr;
			const auto      repaired = S().repair.old ? S().repair.old.get().get() : nullptr;  // build 129: it stands in the same place for a frame or two
			std::int32_t    lastBody = -1;
			bool            lastOk = false;
			int             count = 0;
			RE::TESObjectREFR* lastRef = nullptr;
			for (int i = 0; i < found.count && count < a_max; ++i) {
				const auto& hit = found.hits[i];
				const auto  id = hit.hitBodyInfo.bodyId;
				const auto  body = static_cast<std::int32_t>(id.m_value);
				if (body < 0 || body >= havok->m_bodyManager.m_bodies.m_size) {
					continue;
				}
				auto filter = hit.hitBodyInfo.shapeCollisionFilterInfo.storage.filter;
				if (filter == 0xFFFFFFFF) {
					filter = havok->m_bodyManager.m_bodies.m_data[body].m_collisionFilterInfo;  // the shape has none of its own
				}
				const int layer = static_cast<int>(filter & 0x7F);
				if (layer >= 64 || !(kSolid >> layer & 1)) {
					continue;
				}
				if (body != lastBody) {
					lastBody = body;
					const auto obj = RE::bhkUtilFunctions::GetAVObjectFromBodyID(havok, id);
					lastRef = obj ? RE::TESObjectREFR::FindReferenceFor3D(obj) : nullptr;
					lastOk = !lastRef || (lastRef != crate && lastRef != old && lastRef != repaired && lastRef->GetFormType() != RE::ENUM_FORM_ID::kACHR);
				}
				if (!lastOk) {
					continue;
				}
				const Vec3  point = ToMetres({ hit.position.x / kHavok, hit.position.y / kHavok, hit.position.z / kHavok });
				const float distance = (a_centre - point).Length();
				if (std::fabs(distance - a_radius - hit.fraction.storage / kHavok / kUnitsPerMetre) > 0.05f) {
					++s.solid.odd;
				}
				if (distance >= a_radius) {
					continue;  // it answers with everything in the box round the sphere
				}
				if (distance < s.solid.nearest) {
					s.solid.nearest = distance;
					s.solid.layer = layer;
					s.solid.ref = lastRef ? lastRef->GetFormID() : 0;
					s.solid.base = lastRef && lastRef->GetObjectReference() ? lastRef->GetObjectReference()->GetFormID() : 0;
					s.solid.at = point;
				}
				a_points[count++] = point;
			}
			if (!(found.capacity & 0x80000000u)) {
				RE::hkContainerHeapAllocator::GetSingleton()->BufFree(found.hits, static_cast<std::int32_t>((found.capacity & 0x3FFFFFFF) * sizeof(RE::hknpCollisionResult)));
			}
			const double took = Platform::NowSeconds() - started;
			++s.solid.queries;
			s.solid.found += count;
			s.solid.time += took;
			s.solid.worst = std::max(s.solid.worst, took);
			return count;
		}

		// ------------------------------------------------------------------ input layer

		// layout check: every PlayerInputHandler keeps a reference to PlayerControls::data at +0x10
		bool IsHandler(RE::PlayerControls* a_pc, void* a_handler)
		{
			return a_handler && *reinterpret_cast<void**>(static_cast<std::byte*>(a_handler) + 0x10) == &a_pc->data;
		}

		// Build 50: looking around and changing between first and third person, off while the camera is fixed. The player would be
		// turning a view they can't see, and find it somewhere else afterwards.
		int SetViewHandlers(bool a_enabled)
		{
			const auto pc = RE::PlayerControls::GetSingleton();
			int        found = 0;
			if (!pc) {
				return found;
			}
			for (void* const handler : { static_cast<void*>(pc->lookHandler), static_cast<void*>(pc->togglePOVHandler) }) {
				if (IsHandler(pc, handler)) {
					reinterpret_cast<RE::BSInputEventUser*>(handler)->inputEventHandlingEnabled = a_enabled;
					++found;
				}
			}
			if (!a_enabled) {
				pc->data.lookInputVec = { 0.0f, 0.0f };  // a stick held at that moment would keep turning it
				pc->data.lookInputVecNormalized = { 0.0f, 0.0f };
			}
			return found;
		}

		// Switches the player's own input handlers (walk, sprint, jump, sneak...) off and on.
		// Build 3 used a BSInputEnableManager layer instead; the HUD listens to those
		// "user event enabled" changes and hid itself completely while riding.
		void SetRideHandlers(bool a_enabled)
		{
			const auto pc = RE::PlayerControls::GetSingleton();
			if (!pc) {
				return;
			}
			auto valid = [&](void* a_handler) { return IsHandler(pc, a_handler); };
			static int checked = -1;
			if (checked < 0) {
				checked = valid(pc->movementHandler) && valid(pc->jumpHandler) && valid(pc->sneakHandler) ? 1 : 0;
				REX::INFO("PlayerControls layout check: {}", checked ? "ok" : "FAILED (falling back to the input enable layer)");
			}
			if (!checked) {
				return;
			}
			auto set = [&](void* a_handler) {
				if (valid(a_handler)) {
					reinterpret_cast<RE::BSInputEventUser*>(a_handler)->inputEventHandlingEnabled = a_enabled;  // BSInputEventUser is the first base
				}
			};
			set(pc->movementHandler);
			set(pc->sprintHandler);
			set(pc->autoMoveHandler);
			set(pc->toggleRunHandler);
			set(pc->runHandler);
			set(pc->jumpHandler);
			set(pc->sneakHandler);
			if (Cfg().blockFighting) {
				set(pc->attackHandler);  // attack and block
				set(pc->meleeThrowHandler);
				set(pc->readyWeaponHandler);
			}
			if (!a_enabled) {
				pc->data.moveInputVec = { 0.0f, 0.0f };  // a key held when getting on would keep walking
				pc->data.autoMove = false;
			}
		}

		bool RideHandlersUsable()
		{
			const auto pc = RE::PlayerControls::GetSingleton();
			if (!pc || !pc->movementHandler) {
				return false;
			}
			return *reinterpret_cast<void**>(reinterpret_cast<std::byte*>(pc->movementHandler) + 0x10) == &pc->data;
		}

		// The Pip-Boy while riding: in third person the game switches to first person to raise it, and the riding
		// view stays in third person, so the menu opened with the Pip-Boy out of view and couldn't be closed
		// (build 11 test). Until there's a first-person view on the bike it's switched off while riding, as quest
		// scripts do: one input enable layer, made when getting on and let go when
		// getting off (the game frees a layer once nobody else holds it), so nothing is kept across loads.
		// Held by a plain pointer, not a smart pointer in the state, so nothing calls into the game when the
		// plugin's statics are torn down at exit.
		// The game keeps the combined "enabled" user-event flags (all layers in use ANDed, a set bit = enabled) at +0x118
		// of the input enable manager: its own recompute (0x14166AB60) writes them there. CommonLibF4's header has
		// cachedInputUserEventsFlags 4 bytes early under MSVC (the empty BSTSingletonSDM base takes a byte, so cacheLock
		// lands at 0x10C, not 0x110): build 12 read the lock's counter there, which always showed "off". Log only.
		static_assert(offsetof(RE::BSInputEnableManager, cachedInputUserEventsFlags) == 0x114, "CommonLibF4 layout changed: recheck the +0x118 read");
		std::uint32_t EnabledUserEvents(const RE::BSInputEnableManager* a_mgr)
		{
			return *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a_mgr) + 0x118);
		}
		std::uint32_t EnabledOtherEvents(const RE::BSInputEnableManager* a_mgr)
		{
			return *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(a_mgr) + 0x11C);
		}

		// Build 46: the switches the game's own scripts and the power armor station use.
		// - "main four" (user event 0x100): the Pip-Boy and its shortcuts. Start / Esc stay alive.
		// - "favorites" (other event 0x20): the D-pad and number keys, which could put a weapon in her hand.
		// - "activation" (other event 0x2): A on doors, people and things, and their prompts. Getting off and putting a core in
		//   read the button themselves.
		// Builds 12-45 turned off "menu controls" (user event 0x8) instead. That one stops all of this too, but also every
		// button of the menus themselves, Start / Esc and saving: no pause menu while riding, and build 44's Modify screen
		// couldn't be closed. Never use it here. Under the Modify screen (a_underScreen) only the Pip-Boy is turned off: the
		// screen takes the other buttons itself.
		// - Build 82, Arli: "I want to block VATS while riding": "VATS" (user event 0x800) too while riding, as the game's scripts
		//   switch it (InputEnableLayer.EnableVATS). Up to build 81 only input mode 1's movement layer had it.
		// - Build 105, Arli: the Pip-Boy works on the bike. While riding "main four" stays on; "Pip-Boy light" (other event 0x40)
		//   is off instead, so a tap of the Pip-Boy button opens it and a hold is only the headlight's switch (SwitchHeadlight), as
		//   in power armor (the game's PipboyHandler, 1077010, switches its light on a hold only with 0x40 on, and doesn't open
		//   it after a hold either way). Under the Modify screen the Pip-Boy stays off, as before.
		// - Build 164: "activating" (other event 0x02) is off under the Modify screen too, as while riding. The screen doesn't pause the game, so the
		//   player's own controls go on behind it (DDBE50 stops only for menus that do), and E, which chooses there now, comes by the name
		//   "Activate": the same press could have had her get on the bike. The gamepad's A is "Accept" there and never did.
		void BlockPipboy(bool a_block, bool a_underScreen)
		{
			auto& s = S();
			if (a_block == (s.pipboyLayer != nullptr) || (a_block && !a_underScreen && !Cfg().blockPipboy)) {
				return;
			}
			using U = RE::UserEvents::USER_EVENT_FLAG;
			using O = RE::OtherInputEvents::OTHER_EVENT_FLAG;
			constexpr auto sender = RE::UserEvents::SENDER_ID::kMenu;  // as the game's own code does for these
			const auto     mgr = RE::BSInputEnableManager::GetSingleton();
			if (!mgr) {
				REX::WARN("BSInputEnableManager unavailable; the Pip-Boy is {}", a_block ? "not blocked" : "left as it is");
				s.pipboyLayer = nullptr;
				return;
			}
			const auto set = [&](std::uint32_t a_layer, bool a_on) {
				mgr->EnableUserEvent(a_layer, static_cast<U>(s.pipboyUser), a_on, sender);
				if (s.pipboyOthers) {
					mgr->EnableOtherEvent(a_layer, static_cast<O>(s.pipboyOthers), a_on, sender);
				}
			};
			const std::uint32_t userBefore = EnabledUserEvents(mgr), otherBefore = EnabledOtherEvents(mgr);
			if (a_block) {
				RE::BSTSmartPointer<RE::BSInputEnableLayer> layer;
				if (!mgr->AllocateNewLayer(layer, "Roadworthy Pip-Boy") || !layer) {
					REX::WARN("could not make an input enable layer; the Pip-Boy is not blocked");
					return;
				}
				s.pipboyLayer = layer.get();
				s.pipboyLayer->IncRef();  // our own reference, kept after 'layer' lets go of its one
				s.pipboyOthers = a_underScreen ? static_cast<std::uint32_t>(std::to_underlying(O::kActivation)) : static_cast<std::uint32_t>(std::to_underlying(O::kFavorites) | std::to_underlying(O::kActivation) | std::to_underlying(O::kPipboyLight));
				s.pipboyUser = static_cast<std::uint32_t>(a_underScreen ? std::to_underlying(U::kMainFour) : std::to_underlying(U::kVATS));
				set(s.pipboyLayer->layerID, false);
				REX::INFO("{} off on input layer {} (enabled controls 0x{:X} -> 0x{:X}, others 0x{:X} -> 0x{:X})", a_underScreen ? "Pip-Boy and activating" : "VATS, favorites, activating and the Pip-Boy light (the Pip-Boy itself stays on)", s.pipboyLayer->layerID, userBefore,
					EnabledUserEvents(mgr), otherBefore, EnabledOtherEvents(mgr));
			} else {
				const auto id = s.pipboyLayer->layerID;
				set(id, true);
				static_cast<void>(s.pipboyLayer->DecRef());  // the game frees the layer when only its own reference is left
				s.pipboyLayer = nullptr;
				REX::INFO("riding's controls back on: input layer {} let go (enabled controls 0x{:X} -> 0x{:X}, others 0x{:X} -> 0x{:X})", id, userBefore, EnabledUserEvents(mgr), otherBefore, EnabledOtherEvents(mgr));
			}
		}

		void BlockPlayerInput(bool a_block, bool a_underScreen = false)
		{
			auto& s = S();
			BlockPipboy(a_block, a_underScreen);
			if (s.inputBlocked == a_block) {
				return;
			}
			if (Cfg().inputMode == 0 && RideHandlersUsable()) {
				SetRideHandlers(!a_block);
				s.inputBlocked = a_block;
				REX::INFO("player controls {}", a_block ? "off: walk, run, jump, sneak (input handlers)" : "restored (input handlers)");
				return;
			}

			const auto mgr = RE::BSInputEnableManager::GetSingleton();
			if (!mgr) {
				REX::WARN("BSInputEnableManager unavailable; movement not blocked");
				return;
			}
			if (!s.inputLayer) {
				if (!mgr->AllocateNewLayer(s.inputLayer, "Roadworthy") || !s.inputLayer) {
					REX::WARN("could not allocate input enable layer; movement not blocked");
					return;
				}
			}
			using F = RE::UserEvents::USER_EVENT_FLAG;
			auto bits = std::to_underlying(F::kMovement) | std::to_underlying(F::kJumping) | std::to_underlying(F::kSneaking);
			if (Cfg().blockFighting) {
				bits |= std::to_underlying(F::kFighting) | std::to_underlying(F::kVATS);
			}
			if (a_block) {
				s.blockedBits = bits;
			}
			mgr->EnableUserEvent(s.inputLayer->layerID, static_cast<F>(s.blockedBits), !a_block, RE::UserEvents::SENDER_ID::kGameplay);
			s.inputBlocked = a_block;
			REX::INFO("player controls {} (input enable layer; the HUD hides while it's active)", a_block ? "blocked" : "restored");
		}

		// ------------------------------------------------------------------ 3D helpers

		// The engine's matrices are row-vector style (a ref turned by +z shows its forward at
		// (sin z, cos z), while the stored matrix reads as a standard Rz(+z)): world = local * parent,
		// and a child offset is rotated by the parent's transpose in our column-vector terms.
		// a_row = false is the plain column-vector reading used up to phase 2 build 2.
		void PropagateWorld(RE::NiAVObject* a_obj, const RE::NiTransform& a_parentWorld, bool a_row, int a_depth = 0)
		{
			if (!a_obj || a_depth > 32) {
				return;
			}
			const Mat3  pR = FromNi(a_parentWorld.rotate);
			const Mat3  lR = FromNi(a_obj->local.rotate);
			const Vec3  lT = FromNi(a_obj->local.translate);
			const Vec3  pT = FromNi(a_parentWorld.translate);
			const float ps = a_parentWorld.scale;

			RE::NiTransform w = a_obj->world;
			w.rotate = ToNi(a_row ? lR * pR : pR * lR);
			const Vec3 t = (a_row ? pR.Transposed() : pR) * lT * ps + pT;
			w.translate = { t.x, t.y, t.z };
			w.scale = ps * a_obj->local.scale;
			a_obj->world = w;

			if (auto node = a_obj->IsNode()) {
				auto& kids = node->children;
				for (decltype(kids.capacity()) i = 0; i < kids.capacity(); ++i) {
					if (auto& kid = kids[i]) {
						PropagateWorld(kid.get(), w, a_row, a_depth + 1);
					}
				}
			}
		}

		RE::NiTransform ComposeWorld(const RE::NiTransform& a_parentWorld, const RE::NiTransform& a_local, bool a_row)
		{
			const Mat3      pR = FromNi(a_parentWorld.rotate);
			const Mat3      lR = FromNi(a_local.rotate);
			const Vec3      lT = FromNi(a_local.translate);
			const Vec3      pT = FromNi(a_parentWorld.translate);
			const float     ps = a_parentWorld.scale;
			RE::NiTransform w = a_parentWorld;
			w.rotate = ToNi(a_row ? lR * pR : pR * lR);
			const Vec3 t = (a_row ? pR.Transposed() : pR) * lT * ps + pT;
			w.translate = { t.x, t.y, t.z };
			w.scale = ps * a_local.scale;
			return w;
		}

		RE::BSFlattenedBoneTree* FindBoneTree(RE::NiAVObject* a_obj, int a_depth)
		{
			static const std::uintptr_t vt = REL::Relocation<std::uintptr_t>{ RE::VTABLE::BSFlattenedBoneTree[0] }.address();
			if (!a_obj || a_depth > 6) {
				return nullptr;
			}
			if (*reinterpret_cast<const std::uintptr_t*>(a_obj) == vt) {
				return static_cast<RE::BSFlattenedBoneTree*>(a_obj);
			}
			if (auto node = a_obj->IsNode()) {
				auto& kids = node->children;
				for (decltype(kids.capacity()) i = 0; i < kids.capacity(); ++i) {
					if (auto r = kids[i] ? FindBoneTree(kids[i].get(), a_depth + 1) : nullptr) {
						return r;
					}
				}
			}
			return nullptr;
		}

		RE::NiTransform ParentWorld(RE::NiAVObject* a_root)
		{
			if (a_root->parent) {
				return a_root->parent->world;
			}
			RE::NiTransform id;
			id.rotate = ToNi(Mat3{});
			id.translate = { 0, 0, 0 };
			id.scale = 1.0f;
			return id;
		}

		// ------------------------------------------------------------------ render

		void Calibrate(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root)
		{
			auto& s = S();
			s.calibrated = true;
			s.eulerConv = -1;

			const RE::NiPoint3 keepPos = a_ref->data.location;
			const Mat3         before = FromNi(a_root->local.rotate);

			const RE::NiPoint3 test{ 0.3f, -0.2f, 0.7f };
			a_ref->SetAngleOnReference(test);
			a_ref->SetLocationOnReference(keepPos);
			a_ref->Update3DPosition(true);

			const Vec3 used{ a_ref->data.angle.x, a_ref->data.angle.y, a_ref->data.angle.z };
			const Mat3 after = FromNi(a_root->local.rotate);

			if (EulerFit::Error(before, after) < 1e-3f) {
				REX::WARN("calibration: Update3DPosition did not change the node rotation; using node-only rendering");
				return;
			}
			float     err = 0.0f;
			const int conv = EulerFit::Find(after, used, err);
			REX::INFO("calibration: angle convention {} (order {}{}{}), max error {:.4f}",
				conv, EulerFit::OrderName(conv), (conv / 6) % 2 ? " negated" : "", conv / 12 ? " transposed" : "", err);
			if (err < 0.01f) {
				s.eulerConv = conv;
			} else {
				REX::WARN("calibration: no convention matches; using node-only rendering");
			}
		}

		void RenderEngine(RE::TESObjectREFR* a_ref, const Vec3& a_worldT, const Mat3& a_R)
		{
			auto& s = S();
			s.lastAngles = EulerFit::Solve(s.eulerConv, a_R, s.lastAngles);
			a_ref->SetLocationOnReference(ToGame(a_worldT));
			a_ref->SetAngleOnReference({ s.lastAngles.x, s.lastAngles.y, s.lastAngles.z });
			a_ref->Update3DPosition(true);
		}

		// a_stored is the matrix to store as the root's world rotation; a_fwd the physics forward axis
		void RenderNode(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root, const Vec3& a_worldT, const Mat3& a_stored, const Vec3& a_fwd, bool a_row)
		{
			const auto  pw = ParentWorld(a_root);
			const Mat3  pR = FromNi(pw.rotate);
			const float ps = pw.scale != 0.0f ? pw.scale : 1.0f;
			const auto  gameT = ToGame(a_worldT);
			const Vec3  rel = (Vec3{ gameT.x, gameT.y, gameT.z } - FromNi(pw.translate)) / ps;
			const Vec3  l = a_row ? pR * rel : pR.Transposed() * rel;
			a_root->local.rotate = ToNi(a_row ? a_stored * pR.Transposed() : pR.Transposed() * a_stored);
			a_root->local.translate = { l.x, l.y, l.z };

			const Vec3 fwd = a_fwd;
			a_ref->data.location.x = gameT.x;
			a_ref->data.location.y = gameT.y;
			a_ref->data.location.z = gameT.z;
			a_ref->data.angle.x = 0.0f;
			a_ref->data.angle.y = 0.0f;
			a_ref->data.angle.z = std::atan2(fwd.x, fwd.y);
		}

		// physics rotation (columns = body right, forward, up in world)
		Mat3 BodyRotation(const Quat& a_q)
		{
			return a_q.ToMat3();
		}

		// the model's own axes in world: the body rotation turned by ModelYawDeg about body up (the bike model faces -Y)
		Mat3 ModelRotation(const Mat3& a_body)
		{
			const float yaw = Cfg().modelYawDeg * 0.017453293f;
			if (yaw == 0.0f) {
				return a_body;
			}
			return a_body * Quat::AxisAngle({ 0, 0, 1 }, yaw).ToMat3();
		}

		bool ApplyTransform(RE::TESObjectREFR* a_ref, const Vec3& a_pos, const Quat& a_rot)
		{
			auto root = a_ref->Get3D();
			if (!root) {
				return false;
			}
			auto&       s = S();
			const auto& cfg = Cfg();

			const Mat3 R = BodyRotation(a_rot);
			const Vec3 worldM = a_pos + R * Vec3{ 0, 0, cfg.visualOffsetZ };
			// what the engine stores for a rotation R is its transpose (row-vector matrices);
			// storing R itself mirrored every rotation on screen (phase 2 build 2)
			const bool row = cfg.renderTranspose;
			const Mat3 M = ModelRotation(R);
			const Mat3 stored = row ? M.Transposed() : M;

			if (cfg.renderMethod == 0 && !s.calibrated) {
				Calibrate(a_ref, root);
				root = a_ref->Get3D();
				if (!root) {
					return false;
				}
			}

			const int method = (cfg.renderMethod == 0 && s.eulerConv >= 0) ? 0 : 1;
			if (method != s.activeMethod) {
				s.activeMethod = method;
				REX::INFO("render method: {}", method == 0 ?
				                                    "engine path (SetLocationOnReference + SetAngleOnReference + Update3DPosition) + world propagation" :
				                                    "3D root local transform + world propagation");
			}

			if (method == 0) {
				RenderEngine(a_ref, worldM, stored);
			} else {
				RenderNode(a_ref, root, worldM, stored, M.Col(1), row);
			}
			root = a_ref->Get3D();
			if (!root) {
				return false;
			}

			// Does the engine already update the world transforms itself? (checked once and logged)
			const auto target = ToGame(worldM);
			const auto& wt = root->world.translate;
			const bool engineDidWorld = method == 0 && std::fabs(wt.x - target.x) < 1.0f && std::fabs(wt.y - target.y) < 1.0f && std::fabs(wt.z - target.z) < 1.0f &&
			                            EulerFit::Error(FromNi(root->world.rotate), stored) < 1e-3f;
			if (s.renderLogFrames < 1) {
				++s.renderLogFrames;
				REX::INFO("render check: engine updated world transform itself: {}; storing {} rotation", engineDidWorld, row ? "transposed (row-vector)" : "plain");
				if (auto node = root->IsNode()) {
					auto& kids = node->children;
					for (decltype(kids.capacity()) i = 0; i < kids.capacity(); ++i) {
						if (auto& kid = kids[i]) {
							const Vec3 lT = FromNi(kid->local.translate);
							const Vec3 a = FromNi(root->world.rotate) * lT + FromNi(root->world.translate);
							const Vec3 b = FromNi(root->world.rotate).Transposed() * lT + FromNi(root->world.translate);
							const Vec3 w = FromNi(kid->world.translate);
							REX::INFO("  child '{}' local t ({:.1f}, {:.1f}, {:.1f}); world t ({:.1f}, {:.1f}, {:.1f}); column rule ({:.1f}, {:.1f}, {:.1f}); row rule ({:.1f}, {:.1f}, {:.1f})",
								kid->name.c_str(), lT.x, lT.y, lT.z, w.x, w.y, w.z, a.x, a.y, a.z, b.x, b.y, b.z);
						}
					}
				}
			}
			if (!engineDidWorld) {
				PropagateWorld(root, ParentWorld(root), row);
			}
			// a freshly loaded ref fades in over several frames; the bike is always close, so keep it fully faded in
			if (const auto fade = root->IsFadeNode()) {
				fade->currentFade = 1.0f;
			}
			return true;
		}

		// ------------------------------------------------------------------ crate placement

		float PlayerYaw() { return Player()->data.angle.z; }

		// ground height under a point, or a_fallback
		float GroundZ(const Vec3& a_at, float a_fallback)
		{
			const auto r = CastRay(a_at + Vec3{ 0, 0, 3.0f }, a_at - Vec3{ 0, 0, 30.0f });
			return r.hit.hit ? r.hit.point.z : a_fallback;
		}

		void RememberPlacement()
		{
			auto&      s = S();
			const auto ref = CrateRef();
			if (!ref) {
				return;
			}
			const auto& st = s.vehicle.State();
			s.saved.valid = true;
			// the bike's own cell (up to build 17 the player's: a save made indoors put the bike indoors)
			if (const auto cell = ref->GetParentCell()) {
				CellSpace(cell, s.saved.worldFormID, s.saved.interiorFormID);
			} else {
				PlayerSpace(s.saved.worldFormID, s.saved.interiorFormID);
			}
			s.saved.pos = st.pos;
			s.saved.rot = st.rot;
		}

		// exterior cell grid of a position in metres (cells are 4096 game units square)
		std::pair<int, int> GridOf(const Vec3& a_pos)
		{
			const auto g = ToGame(a_pos);
			return { static_cast<int>(std::floor(g.x / 4096.0f)), static_cast<int>(std::floor(g.y / 4096.0f)) };
		}

		// why the crate ref needs moving to another cell, or nullptr when it is where it belongs
		// a_pos is unused: the ref's own location (the model origin) decides, since that is what the game files it by.
		// Hysteresis: it must be over 128 units (1.8 m) past the border, so it never flips back and forth.
		const char* CellProblem(RE::TESObjectREFR* a_ref, [[maybe_unused]] const Vec3& a_pos, std::string& a_detail)
		{
			const auto rc = a_ref->GetParentCell();
			if (!rc || rc->IsInterior()) {
				return nullptr;
			}
			const auto ext = rc->cellData.exterior;
			const auto& loc = a_ref->data.location;
			const int   gx = static_cast<int>(std::floor(loc.x / 4096.0f));
			const int   gy = static_cast<int>(std::floor(loc.y / 4096.0f));
			constexpr float kMargin = 128.0f;
			const bool  outside = ext && (loc.x < ext->cellX * 4096.0f - kMargin || loc.x >= (ext->cellX + 1) * 4096.0f + kMargin ||
                                         loc.y < ext->cellY * 4096.0f - kMargin || loc.y >= (ext->cellY + 1) * 4096.0f + kMargin);
			if (outside) {
				a_detail = std::format("ref cell {:08X} ({},{}), crate is in ({},{})", rc->GetFormID(), ext->cellX, ext->cellY, gx, gy);
				return "crossed a cell border";
			}
			if (!rc->IsAttached()) {
				a_detail = std::format("ref cell {:08X} state {}", rc->GetFormID(), static_cast<int>(rc->cellState));
				return "its cell is no longer attached";
			}
			return nullptr;
		}

		const char* MotionName(const RE::hknpBody* a_body);

		// the bike's physics body id, or 0xFFFFFFFF without one (build 17: the collision switch follows the body)
		std::uint32_t BikeBodyId(RE::TESObjectREFR* a_ref)
		{
			const auto root = a_ref ? a_ref->Get3D() : nullptr;
			const auto obj = root ? netimmerse_cast<RE::bhkNPCollisionObject*>(root->collisionObject.get()) : nullptr;
			const auto body = obj ? obj->GetBody() : nullptr;
			return body ? body->m_id.m_value : 0xFFFFFFFFu;
		}

		// what the bike looks like to the game, before and after a cell move (log only)
		std::string BikeCellState(RE::TESObjectREFR* a_ref)
		{
			const auto cell = a_ref->GetParentCell();
			std::string out = "cell ";
			if (!cell) {
				out += "none";
			} else if (cell->IsInterior() || !cell->cellData.exterior) {
				out += std::format("{:08X} (interior)", cell->GetFormID());
			} else {
				out += std::format("{:08X} ({},{}) state {}", cell->GetFormID(), cell->cellData.exterior->cellX, cell->cellData.exterior->cellY,
					static_cast<int>(cell->cellState));
			}
			const auto root = a_ref->Get3D();
			if (!root) {
				return out + ", no 3D";
			}
			// is the 3D hung under this cell's node? (pointers compared only, never followed)
			const void* cell3D = cell && cell->loadedData ? static_cast<const void*>(cell->loadedData->cell3D.get()) : nullptr;
			int         depth = -1, k = 1;
			for (auto n = root->parent; n && k < 16; n = n->parent, ++k) {
				if (cell3D && static_cast<const void*>(n) == cell3D) {
					depth = k;
					break;
				}
			}
			const auto parent = root->parent;
			out += std::format(", 3D {:X} under '{}' ({}), ", reinterpret_cast<std::uintptr_t>(root), parent ? parent->name.c_str() : "-",
				depth > 0 ? std::format("this cell's node {} up", depth) : "not under this cell's node");
			const auto obj = netimmerse_cast<RE::bhkNPCollisionObject*>(root->collisionObject.get());
			const auto body = obj ? obj->GetBody() : nullptr;
			if (body) {
				out += std::format("body {} {} filter {:08X}", body->m_id.m_value, MotionName(body), body->m_collisionFilterInfo);
			} else {
				out += obj ? "no body" : "no collision";
			}
			return out;
		}

		// Build 17. A reference belongs to a cell and its 3D hangs under that cell's node; a bike left in the cell it
		// was made in was culled or unloaded with that cell (phase 2 build 4). Up to build 16 it was replaced by a new
		// reference at every border, which drew the new one upright for a frame and left the old one in the save. Now the
		// same reference is moved with the game's own cell change, the one its MoveTo uses
		// (TESObjectREFR::MoveRefToNewSpace): outdoors it picks the cell at the reference's position, takes the reference
		// out of the old cell's list into the new one's, and keeps the 3D when both cells are attached. It may give the
		// bike a new physics body; UpdateBodyMotion and the collision switch follow the body.
		void MoveBikeToItsCell(RE::TESObjectREFR* a_ref, const char* a_why, const std::string& a_detail, double a_now)
		{
			auto&      s = S();
			const auto from = a_ref->GetParentCell();
			const auto world = from && !from->IsInterior() ? from->worldSpace : nullptr;
			if (!world) {
				REX::WARN("bike needs a new cell ({}: {}) but its cell has no worldspace; retrying in 2 s", a_why, a_detail);
				s.nextMoveTry = a_now + 2.0;
				return;
			}
			const auto   before = BikeCellState(a_ref);
			const double t0 = Platform::NowSeconds();
			a_ref->MoveRefToNewSpace(nullptr, world);
			const double us = (Platform::NowSeconds() - t0) * 1.0e6;
			++s.cellMoves;
			REX::INFO("bike moved into its cell ({}: {}) in {:.0f} us, move {}", a_why, a_detail, us, s.cellMoves);
			REX::INFO("  before: {}", before);
			REX::INFO("  after:  {}", BikeCellState(a_ref));
			std::string still;
			if (const char* problem = CellProblem(a_ref, {}, still)) {
				s.nextMoveTry = a_now + 2.0;
				REX::WARN("  still: {} ({}); retrying in 2 s", problem, still);
			}
		}

		// the split mesh's STAT from Roadworthy.esp when it is enabled and loaded, otherwise the vanilla static
		RE::TESBoundObject* BikeBaseForm()
		{
			auto&               s = S();
			const auto&         cfg = Cfg();
			RE::TESBoundObject* bound = nullptr;
			std::string         info;
			if (cfg.useSplitMesh) {
				const auto dh = RE::TESDataHandler::GetSingleton();
				const auto form = dh ? dh->LookupForm(cfg.splitFormID, cfg.splitPlugin) : nullptr;
				bound = form ? form->As<RE::TESBoundObject>() : nullptr;
				if (bound) {
					info = std::format("split mesh: {:08X} from {} (moving wheels and fork)", form->GetFormID(), cfg.splitPlugin);
				} else {
					info = std::format("vanilla mesh: {} is not enabled or has no form {:03X} (enable it in Vortex for moving wheels)", cfg.splitPlugin, cfg.splitFormID);
				}
			} else {
				info = "vanilla mesh: UseSplitMesh=0";
			}
			if (!bound) {
				const auto form = RE::TESForm::GetFormByID(cfg.crateFormID);
				bound = form ? form->As<RE::TESBoundObject>() : nullptr;
			}
			if (info != s.baseFormInfo) {
				s.baseFormInfo = info;
				REX::INFO("bike base form: {}", info);
			}
			return bound;
		}

		// creates the reference for a body placed at a_pos/a_rot (metres)
		// a_keepMotion: only the reference is replaced (moving it to the player's cell); the physics carries on
		// persistent form flag (FUN_1404FBC00 tests it), for the log
		bool IsPersistentRef(const RE::TESObjectREFR* a_ref) { return (a_ref->formFlags & 0x400) != 0; }

		// Build 19. The bike is kept persistent the way the engine keeps the player's last ridden mount (FUN_140D508B0):
		// promoted with the player as owner. The game saves the flag and the owner list with the reference and makes a
		// persistent reference at every load wherever it is, so the bike the co-save names is always in memory after a
		// load (build 18 Result 1: a bike left in an area that wasn't loaded was missing after the load, and a second one
		// was made). It keeps its own cell and 3D; the game also lists it in the worldspace's persistent cell and keeps
		// its position there up to date in SetLocationOnReference. Promoting twice is harmless (an owner is added once).
		void KeepBike(RE::TESObjectREFR* a_ref, const char* a_why)
		{
			const auto mgr = RE::BGSDynamicPersistenceManager::GetSingleton();
			const bool before = IsPersistentRef(a_ref);
			const bool ok = mgr && mgr->PromoteReference(a_ref, Player());
			REX::INFO("bike {:08X} kept in memory ({}): {}, persistent {} -> {}", a_ref->GetFormID(), a_why,
				!mgr ? "no persistence manager" : ok ? "promoted, owner the player" : "the game refused", before ? "yes" : "no",
				IsPersistentRef(a_ref) ? "yes" : "no");
		}

		// Build 19: before the plugin removes a bike, it hands it back, as the engine does with the previous mount. With no
		// owner left the game clears the persistent flag; if the bike's area isn't loaded (or it's marked for delete and
		// has no 3D) it also unloads it (DemoteReference, ID 2193820 -> FUN_140C243E0, which sets its form ID to 0 in
		// memory). Unloaded isn't deleted: its state stays in the save and the game makes it again when its area loads
		// (build 19 Result 1), unless it's marked for delete first, as the caller does: then the unload stores nothing and
		// drops its entry (FUN_140BEC2B0, build 22). The caller holds a pointer to it, so reading it is safe.
		void LetGoOfBike(RE::TESObjectREFR* a_ref, const char* a_why)
		{
			const auto          mgr = RE::BGSDynamicPersistenceManager::GetSingleton();
			const std::uint32_t id = a_ref->GetFormID();
			const bool          demoted = mgr && mgr->DemoteReference(a_ref, Player());
			const bool          unloaded = a_ref->GetFormID() == 0;
			REX::INFO("bike {:08X} let go ({}): {}", id, a_why,
				!mgr     ? "no persistence manager" :
				!demoted ? std::format("not demoted (other owners, or none), persistent {}", IsPersistentRef(a_ref) ? "yes" : "no") :
				unloaded ? std::string("no longer persistent; the game unloaded it (marked for delete, so its saved state goes too)") :
				           std::string("no longer persistent"));
		}

		bool CreateCrateRef(const Vec3& a_pos, const Quat& a_rot, const char* a_why, bool a_keepMotion = false)
		{
			auto&      s = S();
			auto&      cfg = Cfg();
			const auto cell = Player()->GetParentCell();
			if (!cell) {
				REX::ERROR("spawn failed: player has no parent cell");
				return false;
			}
			if (s.rayLayer < 0) {
				s.rayLayer = ResolveRayLayer();  // a crate restored from a save used to run on layer -1 until it was called over
			}
			const auto bound = BikeBaseForm();
			if (!bound) {
				REX::ERROR("spawn failed: form {:08X} not found or not a placeable object", cfg.crateFormID);
				return false;
			}

			const Mat3 R = BodyRotation(a_rot);
			const Vec3 origin = a_pos + R * Vec3{ 0, 0, cfg.visualOffsetZ };
			const Vec3 fwd = ModelRotation(R).Col(1);

			RE::NEW_REFR_DATA data;
			data.location = ToGame(origin);
			data.direction = { 0.0f, 0.0f, std::atan2(fwd.x, fwd.y) };
			data.object = bound;
			if (cell->IsInterior()) {
				data.interior = cell;
			} else {
				data.world = cell->worldSpace;
			}

			s.crate = RE::TESDataHandler::GetSingleton()->CreateReferenceAtLocation(data);
			const auto ref = CrateRef();
			if (!ref) {
				REX::ERROR("spawn failed: CreateReferenceAtLocation returned no reference");
				return false;
			}
			if (!a_keepMotion) {
				s.vehicle.Configure(cfg);
				s.vehicle.ResetTo(a_pos, a_rot);
				s.lastAngles = { 0, 0, data.direction.z };
				s.awake = true;
				s.restTime = 0.0f;
			}
			s.waitingFor3D = true;
			s.waitStart = Platform::NowSeconds();
			RememberPlacement();
			const auto home = ref->GetParentCell();
			s.no3DSince = 0.0;
			const auto [gx, gy] = GridOf(a_pos);
			REX::INFO("crate created ({}): base {:08X} ({}), ref {:08X}, at ({:.0f}, {:.0f}, {:.0f}) game units, {} cell; ref cell {:08X} state {}, position grid ({},{}), player cell {:08X}",
				a_why, bound->GetFormID(), RE::TESForm::GetFormTypeString(bound->GetFormType()), ref->GetFormID(),
				data.location.x, data.location.y, data.location.z, cell->IsInterior() ? "interior" : "exterior",
				home ? home->GetFormID() : 0, home ? static_cast<int>(home->cellState) : -1, gx, gy, cell->GetFormID());
			KeepBike(ref, a_why);
			return true;
		}

		// body placement a few metres in front of the player
		void FrontOfPlayer(float a_heightAboveGround, Vec3& a_pos, Quat& a_rot)
		{
			auto&       cfg = Cfg();
			const float yaw = PlayerYaw();
			const Vec3  fwd{ std::sin(yaw), std::cos(yaw), 0.0f };
			const Vec3  feet = ToMetres(Player()->data.location);
			a_pos = feet + fwd * cfg.spawnDistance;
			a_pos.z = GroundZ(a_pos, feet.z) + a_heightAboveGround;
			a_rot = Quat::AxisAngle({ 0, 0, 1 }, -yaw);  // body +Y faces the player's forward
		}

		// Build 101: the bike's two falling rules (no wheel near the ground for 3 s, more than 10 m below its last ground contact) took
		// real drops for falls through the world: build 85 Test 2's 10 m off the rocks was put back as it landed, and the bridge near
		// Ten Pines Bluff (about 16 m) would be. Falling through the world means nothing is below the bike any more, which one ray
		// straight down tells (CastRay: past the bike, her, triggers and sensors). Something below: a drop, it falls and lands. Nothing:
		// the reason to put it back (PROGRESS.md, the clean-up list, the bike's "fell through the world" check).
		constexpr float kFallLookDownM = 1000.0f;
		std::string     g_fallWhy;
		const char* FallingWithNothingBelow()
		{
			auto&       s = S();
			const char* falling = s.vehicle.FallingProblem();
			if (!falling) {
				s.fallNoted = false;
				return nullptr;
			}
			const Vec3 at = s.vehicle.State().pos;
			const auto r = CastRay(at, at - Vec3{ 0, 0, kFallLookDownM });
			if (r.hit.hit) {
				if (!s.fallNoted) {
					s.fallNoted = true;
					REX::INFO("falling: {} ({:.1f} m below it, {:.1f} s without a wheel near the ground, {:.0f} km/h); the ground is {:.1f} m below "
							  "the bike ({}, layer {}): left to land",
						falling, s.vehicle.BelowLastContact(), s.vehicle.AirborneSeconds(), s.vehicle.SpeedMS() * 3.6f, r.hit.distance, r.what, r.layerHit);
				}
				return nullptr;
			}
			g_fallWhy = std::format("{} ({:.1f} m below it, {:.1f} s without a wheel near the ground), with nothing below it within {:.0f} m",
				falling, s.vehicle.BelowLastContact(), s.vehicle.AirborneSeconds(), kFallLookDownM);
			return g_fallWhy.c_str();
		}

		void ResetCrateInFront(const char* a_why)
		{
			auto& s = S();
			Vec3  p;
			Quat  q;
			FrontOfPlayer(s.vehicle.RideHeight(), p, q);
			s.vehicle.Configure(Cfg());
			s.vehicle.ResetTo(p, q);
			s.awake = true;
			s.restTime = 0.0f;
			REX::INFO("crate placed in front of player ({})", a_why);
		}

		void DeleteCrateRef(const char* a_why);
		void DeleteOldCrate(const char* a_why);
		void SetBikeCollision(RE::TESObjectREFR* a_ref, bool a_solid);
		const char* MotionName(const RE::hknpBody* a_body);
		void UpdateBodyMotion(RE::TESObjectREFR* a_ref);
		void AnimateParts(RE::TESObjectREFR* a_ref, const Vec3& a_pos, const Quat& a_rot);
		void UpdateLook();
		namespace BikeMesh { std::string Name(const BikeLook::Look& a_look); std::string Strengths(); }
		void PropagateParts();
		void UpdatePose(float a_dt, double a_now);
		void LogCamera(double a_now);
		void KeepRideView();
		void UpdateCoreMeter(double a_now);
		void UpdateTips(double a_now);
		void UpdateDamageIcon(double a_now);
		void LowerCameraBones(bool a_on);
		void ApplyRiderPose(int a_point);
		void NotePosed();
		void SampleRide();
		RE::bhkCharacterController* PlayerCharController();
		void PutControllerWhereSheIs(const char* a_when);  // build 84
		void ForgetFeetFromTheSeat(const char* a_when);    // build 183
		void TakeOffPhysicsStep();                         // build 85
		bool AnimationDriven();
		extern bool                       g_seatedHook;     // build 83, defined with SeatedAskHook
		extern std::atomic<std::uint32_t> g_seatedAnswers;
		extern bool                       g_footSeatedHook;    // build 92, defined with FootPlacementAskHook
		extern std::atomic<std::uint32_t> g_footSeatedAnswers;
		extern bool                       g_fadeAskHook;  // build 99, defined with FadeInsideAskHook
		extern std::atomic<std::uint32_t> g_fadeAsks, g_fadeAsksInside;
		void UpdateDust(RE::TESObjectREFR* a_ref, float a_dt, double a_now);
		void UpdateSmoke(RE::TESObjectREFR* a_ref, float a_dt);
		void UpdateSplashes(RE::TESObjectREFR* a_ref, float a_dt);
		void UpdateStand(float a_dt, double a_now, const Moto::DriveInput& a_input, int a_steps);  // build 160
		void NoteStandSpot(RE::TESObjectREFR* a_ref);
		bool TryInsertCore(const char* a_why);
		void UpdateCore(float a_dt, double a_now, Moto::DriveInput& a_input);
		void NoteHandBrake(double a_now, const Moto::DriveInput& a_input);  // build 202, the log
		void UpdateCoreNode(RE::TESObjectREFR* a_ref);
		void UpdateHeadlight(RE::TESObjectREFR* a_ref);
		void UpdateFlame(RE::TESObjectREFR* a_ref, float a_dt, double a_now);  // build 189
		void UpdateRumble(float a_dt, int a_steps);  // build 198
		void UpdateNoise(float a_dt);  // build 211
		void WatchListeners(double a_now);  // build 212
		void UpdateCompanions(double a_now);  // build 238
		void LetCompanionsFight(const char* a_why);
		std::string NameOf(RE::Actor* a_who);
		void FlameOff(const char* a_why);
		namespace Handlebar1st
		{
			void FollowFork();  // build 91
		}
		void SwitchHeadlight(bool a_keysAllowed, double a_now);
		void LampOff(const char* a_why);
		void TailOff();
		void UpdateWear(float a_dt);
		void LookForBodies(double a_now);
		int  NearBodies(const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max);
		void HitBodies(double a_now);
		void ShareOut(float a_harm, Moto::Impact::Kind a_kind);
		void UpdateWaterEngine(float a_dt, double a_now);
		void TellBroken(std::uint32_t a_before, bool a_say);
		void UpdateHits(RE::TESObjectREFR* a_bike);
		void UpdateInjector(float a_dt);  // build 226
		bool EngineRunning();
		bool Inserting();
		bool GettingOnOrOff() { return S().riding && S().mount.move; }  // builds 179 and 181: a movement of getting on or off is still running
		bool GettingOff() { return GettingOnOrOff() && S().mount.off; }
		bool StartGetOff(const char* a_why);
		bool StartMountMove(const Vec3& a_her);
		void UpdateMountMove(float a_dt);
		void StopInsert(bool a_stopAnimation);
		void PlaceInsertView(const RE::TESObjectREFR* a_ref);
		void MoveCameraRoot(RE::NiNode* a_root, const RE::NiPoint3& a_to);
		Rider::Xf ToXf(const RE::NiTransform& a_t);
		void UpdateMotion(float a_dt);
		void UpdateSound(float a_dt);
		void UpdateTicking(RE::TESObjectREFR* a_ref, float a_dt, double a_now);  // build 232
		float RoadPitch(float* a_load);

		// The game's MoveTo: Papyrus ObjectReference.MoveTo, F4SE's MoveRefrToPosition (Fallout4.exe+1181020, ID 2254251).
		// For a reference that isn't an actor: SetLocationOnReference; if the target cell is loaded, SetAngleOnReference
		// and the 3D root's transform; MoveRefToNewSpace(cell, worldspace) (outdoors the cell at the position is taken,
		// indoors the cell given); then InitHavok when its cell is loaded (build 17 research; Ghidra, 2026-12-11).
		void MoveRefrToPosition(RE::TESObjectREFR* a_ref, RE::TESObjectCELL* a_cell, RE::TESWorldSpace* a_world, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
		{
			using func_t = void (*)(RE::TESObjectREFR*, std::uint32_t*, RE::TESObjectCELL*, RE::TESWorldSpace*, const RE::NiPoint3*, const RE::NiPoint3*);
			static REL::Relocation<func_t> func{ REL::ID(2254251) };
			std::uint32_t noHandle = 0;  // only read when the player is the one moved
			func(a_ref, &noHandle, a_cell, a_world, &a_pos, &a_rot);
		}

		// Build 20. Bringing the bike to her (the holotape's Emergency Recovery; up to build 133 also the keys F7 and F8): the same bike is moved in front of her with the game's MoveTo, the move the game
		// uses for a power armor frame when she steps out (and build 17 uses at cell borders). Up to build 19 the bike was
		// removed and a new one made, and a removed bike whose area wasn't loaded came back from the save at its old spot
		// (build 19 Result 1). The bike is kept persistent (build 19), so it's in memory and can be moved from anywhere,
		// indoors or out. With no bike at all (none made yet, or an unusable one in the save) one is made, as before.
		bool MoveBikeOver(const Vec3& p, const Quat& q, const char* a_why);
		bool MoveBikeTo(const Vec3& p, const Quat& q, RE::TESObjectCELL* cell, RE::TESWorldSpace* world, const char* a_why);
		bool CallBikeOver(const char* a_why)
		{
			auto& s = S();
			Vec3  p;
			Quat  q;
			FrontOfPlayer(s.vehicle.RideHeight(), p, q);
			if (!CrateRef()) {
				if (CreateCrateRef(p, q, a_why)) {
					++s.respawns;
					REX::INFO("crate made in front of player ({}; there was no bike)", a_why);
				}
				return CrateRef() != nullptr;
			}
			return MoveBikeOver(p, q, a_why);
		}

		// the bike there is, to a body placement in the space she is in
		bool MoveBikeOver(const Vec3& p, const Quat& q, const char* a_why)
		{
			const auto cell = Player()->GetParentCell();
			const auto world = cell && !cell->IsInterior() ? cell->worldSpace : nullptr;
			if (!cell || (!cell->IsInterior() && !world)) {
				REX::ERROR("call-over ({}): she has no cell or worldspace; bike not moved", a_why);
				return false;
			}
			return MoveBikeTo(p, q, cell, world, a_why);
		}

		// The move itself. cell: the loaded cell she is in, or (build 145) none: to a_world, wherever p is, loaded or not. There the game's move sets no angle
		// (build 131), so it is set first; the bike stands asleep, placed as it is, and gets its model when its area loads, as one parked far away after a load.
		bool MoveBikeTo(const Vec3& p, const Quat& q, RE::TESObjectCELL* cell, RE::TESWorldSpace* world, const char* a_why)
		{
			auto&                                  s = S();
			const auto                             ref = CrateRef();
			const RE::NiPointer<RE::TESObjectREFR> held = s.crate.get();  // alive through the move
			const auto&                            cfg = Cfg();
			const Mat3                             R = BodyRotation(q);
			const Vec3                             origin = p + R * Vec3{ 0, 0, cfg.visualOffsetZ };
			const Vec3                             fwd = ModelRotation(R).Col(1);
			const RE::NiPoint3                     pos = ToGame(origin);
			const RE::NiPoint3                     rot{ 0.0f, 0.0f, std::atan2(fwd.x, fwd.y) };
			const float                            dist = (ToMetres(ref->data.location) - origin).Length();
			const auto                             before = BikeCellState(ref);
			const double                           t0 = Platform::NowSeconds();
			if (!cell) {
				ref->SetAngleOnReference(rot);
			}
			MoveRefrToPosition(ref, cell, world, pos, rot);
			const double us = (Platform::NowSeconds() - t0) * 1.0e6;

			s.vehicle.Configure(cfg);
			s.vehicle.ResetTo(p, q);
			s.lastAngles = { 0.0f, 0.0f, rot.z };
			s.awake = cell || ref->Get3D();
			s.restTime = 0.0f;
			s.waitingFor3D = true;
			s.waitStart = Platform::NowSeconds();
			s.no3DSince = 0.0;
			s.nextMoveTry = 0.0;
			RememberPlacement();
			if (!cell) {  // it may have no cell now, and she may be somewhere else
				s.saved.worldFormID = world->GetFormID();
				s.saved.interiorFormID = 0;
			}
			s.lost.Found();
			++s.cellMoves;
			REX::INFO("bike {:08X} called over ({}): moved {:.0f} m with the game's MoveTo in {:.0f} us, to ({:.0f}, {:.0f}, {:.0f}) game units in {}, persistent {}",
				ref->GetFormID(), a_why, dist, us, pos.x, pos.y, pos.z, cell ? std::format("{} cell {:08X}", cell->IsInterior() ? "interior" : "exterior", cell->GetFormID()) : std::format("world {:08X}", world->GetFormID()),
				IsPersistentRef(ref) ? "yes" : "no");
			REX::INFO("  before: {}", before);
			REX::INFO("  after:  {}", BikeCellState(ref));
			return true;
		}

		// Build 116: before the plugin lets the bike's model go (it disables the bike), the engine sound stops following it, with the
		// game's own ClearFollowedObject. The game stops every sound that follows a model as the model is let go (Set3D sends the
		// audio manager message 0x1E, whose handler stops them; TEST.md build 115 Test 2), so a sound still following it would be
		// stopped. Let go of, it stays where the bike was until UpdateSound has it follow the new bike's model (the next frame,
		// after the 3D watchdog): the same sound goes on. Up to build 114 the game stopped it; build 115 started a new one, with a
		// dip (the recording's first quarter second rises from quiet).
		// Build 141: the water's sound too.
		void LetSoundsGoOf(RE::TESObjectREFR* a_ref)
		{
			auto&      s = S();
			const auto root = a_ref->Get3D();
			if (s.waterSound.active && root && s.waterSound.follow == root) {
				for (auto& h : s.waterSound.h) {
					h.ClearFollowedObject();
				}
				s.waterSound.follow = nullptr;
			}
			if (s.jet.lowOn && root && s.jet.follow == root) {  // build 189
				s.jet.low.ClearFollowedObject();
				s.jet.follow = nullptr;
			}
			if (!s.sndActive || !root || s.sndFollow != root) {
				return;
			}
			s.snd.ClearFollowedObject();
			s.sndFollow = nullptr;
			s.sndLetGoAt = Platform::NowSeconds();
			REX::INFO("engine sound: (id {}) let go of the bike's model before the bike goes, so the game's stop for that model doesn't reach it", s.snd.soundID);
		}

		void DeleteCrateRef(const char* a_why)
		{
			const RE::NiPointer<RE::TESObjectREFR> held = S().crate ? S().crate.get() : RE::NiPointer<RE::TESObjectREFR>{};  // alive through the let-go
			if (const auto ref = CrateRef()) {
				const std::uint32_t id = ref->GetFormID();
				LetSoundsGoOf(ref);  // build 116: before its model goes
				// build 20: switched off and marked for delete first, as up to build 18, then handed back. Build 19 skipped
				// the first part when the game "freed" it, but that was an unload: it came back from the save, visible.
				ref->Disable();
				ref->SetWantsDelete(true);
				LetGoOfBike(ref, a_why);
				if (ref->GetFormID() != 0) {
					ref->SetDelete(true);  // build 22: the step that takes it out of the save (see DeleteForGood)
				}
				REX::INFO("crate ref {:08X} removed ({})", id, a_why);
			}
			S().crate.reset();
			DeleteOldCrate("cleanup");
		}

		void DeleteOldCrate(const char* a_why)
		{
			auto& s = S();
			if (s.oldCrate) {
				if (const auto old = s.oldCrate.get().get()) {
					old->Disable();
					old->SetWantsDelete(true);
					old->SetDelete(true);  // build 22
					REX::INFO("old crate ref {:08X} removed ({}, {:.0f} ms after its replacement was created)", old->GetFormID(), a_why,
						(Platform::NowSeconds() - s.replaceStart) * 1000.0);
				}
				s.oldCrate.reset();
			}
		}

		// respawn from the saved placement when the player is in the same world/interior
		void TryRespawnSaved(const char* a_why)
		{
			auto& s = S();
			if (!s.saved.valid || CrateRef()) {
				return;
			}
			std::uint32_t world = 0, interior = 0;
			PlayerSpace(world, interior);
			if (world != s.saved.worldFormID || interior != s.saved.interiorFormID || (world == 0 && interior == 0)) {
				return;
			}
			CreateCrateRef(s.saved.pos, s.saved.rot, a_why);
		}

		// one of the plugin's two bike base forms (the split mesh's activator, or the vanilla one when it's off)
		bool IsBikeBase(const RE::TESBoundObject* a_base)
		{
			if (!a_base) {
				return false;
			}
			const auto& cfg = Cfg();
			const auto  dh = RE::TESDataHandler::GetSingleton();
			const auto  split = dh ? dh->LookupForm(cfg.splitFormID, cfg.splitPlugin) : nullptr;
			return (split && static_cast<const RE::TESForm*>(a_base) == split) || a_base->GetFormID() == cfg.crateFormID;
		}

		// Build 18. The game saves the bike like any other object, so after a load the same reference is back in the
		// world. The co-save names it; it's picked up here on the first frame after the load. kUnusable: the bike is made
		// from the co-save placement as before (TryRespawnSaved).
		// Build 19: the bike is kept persistent (KeepBike), so the game makes it at the load wherever it is and it's always
		// found. kNotInMemory only happens for a save from before build 19 with the bike left in an area that isn't
		// loaded: the game makes it when that area loads, so the plugin waits for it (AwaitSavedBike) instead of making a
		// second one (build 18 Result 1). a_retry: a quiet look from the wait.
		enum class Pickup
		{
			kTaken,
			kNotInMemory,
			kUnusable
		};

		Pickup AdoptSavedBike(bool a_retry)
		{
			auto&               s = S();
			const auto&         cfg = Cfg();
			const std::uint32_t id = s.savedBikeID;
			const auto          form = RE::TESForm::GetFormByID(id);
			if (!form) {
				if (!a_retry) {
					REX::INFO("bike {:08X} named in the save isn't in memory yet (a save from before build 19, the bike left in an area "
							  "that isn't loaded): waiting for the game to make it when its area loads; no new bike meanwhile", id);
				}
				return Pickup::kNotInMemory;
			}
			s.savedBikeID = 0;
			const auto ref = form->IsReference();
			const auto base = ref ? ref->GetObjectReference() : nullptr;
			const char* problem = !ref                 ? "not a reference" :
			                      ref->IsDeleted()     ? "deleted" :
			                      ref->IsDisabled()    ? "disabled" :
			                      !IsBikeBase(base)    ? "its base form isn't the bike's" :
			                                             nullptr;
			if (problem) {
				REX::WARN("bike {:08X} named in the save can't be used ({}); falling back to the saved placement", id, problem);
				return Pickup::kUnusable;
			}

			// The body placement: the co-save's (exact, with lean and pitch) when it matches where the game put the
			// reference; otherwise upright at the reference, facing its heading.
			const Vec3 origin = ToMetres(ref->data.location);  // the model origin, as the game saved it
			float      gap = -1.0f;
			if (s.saved.valid) {
				gap = (s.saved.pos + BodyRotation(s.saved.rot) * Vec3{ 0, 0, cfg.visualOffsetZ } - origin).Length();
			}
			const bool useSaved = gap >= 0.0f && gap < 2.0f;
			Vec3       pos;
			Quat       rot;
			if (useSaved) {
				pos = s.saved.pos;
				rot = s.saved.rot;
			} else {
				// the reference's heading is the model's; the body's differs from it by ModelYawDeg
				const float a = ref->data.angle.z;
				const Vec3  f = ModelRotation(Quat::AxisAngle({ 0, 0, 1 }, -a).ToMat3()).Col(1);
				const float heading = a + WrapAngle(a - std::atan2(f.x, f.y));
				rot = Quat::AxisAngle({ 0, 0, 1 }, -heading);
				pos = origin - Vec3{ 0, 0, cfg.visualOffsetZ };
			}

			if (s.rayLayer < 0) {
				s.rayLayer = ResolveRayLayer();
			}
			s.crate = ref->GetHandle();
			s.vehicle.Configure(cfg);
			s.vehicle.ResetTo(pos, rot);
			s.lastAngles = { ref->data.angle.x, ref->data.angle.y, ref->data.angle.z };
			// settles and goes to sleep, as a new bike does. Build 19: only with its 3D. A persistent bike is now also picked
			// up far away, where it has no 3D until she gets near; it can't run physics without it, and awake it would have
			// its cell checked twice a second (CellProblem: "no longer attached"). Asleep it's drawn at this placement when
			// its 3D loads, and wakes when she gets on.
			s.awake = ref->Get3D() != nullptr;
			s.restTime = 0.0f;
			s.waitingFor3D = true;
			s.waitStart = Platform::NowSeconds();
			s.no3DSince = 0.0;
			RememberPlacement();
			const auto& loc = ref->data.location;
			REX::INFO("bike {:08X} from the save picked up{} (no new reference): base {:08X}, at ({:.0f}, {:.0f}, {:.0f}) game units, {}; body placed from {}{}",
				id, a_retry ? " after waiting for it" : "", base->GetFormID(), loc.x, loc.y, loc.z, BikeCellState(ref),
				useSaved   ? std::format("the co-save ({:.2f} m from the reference)", gap) :
				gap < 0.0f ? std::string("the reference (no co-save placement)") :
				             std::format("the reference (the co-save placement was {:.1f} m away)", gap),
				s.awake ? "" : "; parked (no 3D yet)");
			KeepBike(ref, a_retry ? "found after waiting" : "picked up from the save");
			return Pickup::kTaken;
		}

		// Build 19: waiting for the bike of a save from before build 19 (see AdoptSavedBike), looked for twice a second. If
		// she has been within 40 m of where it was saved for 10 s and it still isn't there, its area is loaded and it's gone:
		// it's made from the co-save placement, as build 18 did.
		void AwaitSavedBike(double a_now)
		{
			auto&      s = S();
			const auto got = AdoptSavedBike(true);
			if (got != Pickup::kNotInMemory) {
				s.awaitingSavedBike = false;
				if (got == Pickup::kUnusable) {
					TryRespawnSaved("the saved bike can't be used");
				}
				return;
			}
			std::uint32_t world = 0, interior = 0;
			PlayerSpace(world, interior);
			const bool nearSpot = s.saved.valid && (world || interior) && world == s.saved.worldFormID && interior == s.saved.interiorFormID &&
			                  (s.saved.pos - ToMetres(Player()->data.location)).Length() < 40.0f;
			if (!nearSpot) {
				s.awaitNearSince = 0.0;
			} else if (s.awaitNearSince == 0.0) {
				s.awaitNearSince = a_now;
			} else if (a_now - s.awaitNearSince >= 10.0) {
				REX::WARN("bike {:08X} named in the save still isn't there after {:.0f} s within 40 m of where it was saved; making it from the saved placement",
					s.savedBikeID, a_now - s.awaitNearSince);
				s.awaitingSavedBike = false;
				s.savedBikeID = 0;
				TryRespawnSaved("the saved bike is missing");
			}
		}

		// Build 22. Up to build 20 a removed bike was switched off and marked "wants delete", but never given the deleted flag,
		// the first thing the game's own delete does (Papyrus Delete, ID 2253403). Without it the save kept every one of
		// them. SetDelete(true) (ID 2200787) is that step (Ghidra, 2026-12-12):
		// - not persistent: the game drops its entry from the save's list of changes at once and takes no new ones for it;
		//   the switched-off object itself goes when its area unloads or the game is loaded.
		// - persistent (the static bikes and boxes up to phase 4 build 8, and the two bikes build 19 left): the deleted flag is
		//   saved, and the game's clean-up after the next load (FUN_140C06FE0) makes it non-persistent and releases it.
		// Nothing is released or freed by the plugin.
		void DeleteForGood(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref->IsDisabled()) {
				a_ref->Disable();
			}
			a_ref->SetWantsDelete(true);
			a_ref->SetDelete(true);
		}

		// Only ever things this plugin made: references created in play (FF......) whose base is the mod's own bike (both
		// forms in Roadworthy.esp; only the plugin places those), except the bike in use. Of the two vanilla objects the
		// first builds placed (the static dirty motorcycle, and the box of phase 2) only those already switched off and
		// marked for delete. While the bike in use isn't known, the same goes for the mod's own.
		bool IsLeftover(RE::TESObjectREFR* a_ref, std::uint32_t a_bikeID, const RE::TESForm* a_bike, const RE::TESForm* a_oldBike)
		{
			if (!a_ref || !a_ref->IsCreated() || !a_ref->Is(RE::ENUM_FORM_ID::kREFR) || a_ref->IsDeleted() || a_ref->GetFormID() == a_bikeID) {
				return false;
			}
			const RE::TESForm* base = a_ref->GetObjectReference();
			if (!base) {
				return false;
			}
			const bool marked = a_ref->IsDisabled() && (a_ref->inGameFormFlags & 1) != 0;
			if (base == a_bike || base == a_oldBike) {
				return marked || a_bikeID != 0;
			}
			return marked && (base->GetFormID() == 0x0017935A || base->GetFormID() == 0x000211F7);
		}

		// Twice a second. Once after a load every object in memory is looked through (persistent ones are all there, wherever
		// they are); after that only the cells that have just been attached, whose other leftovers the game makes with them.
		void RemoveLeftovers()
		{
			auto&      s = S();
			const auto tes = RE::TES::GetSingleton();
			const auto dh = RE::TESDataHandler::GetSingleton();
			if (!tes || !dh) {
				return;
			}
			std::vector<RE::TESObjectCELL*> attached, fresh;
			if (tes->interiorCell) {
				if (tes->interiorCell->IsAttached()) {
					attached.push_back(tes->interiorCell);
				}
			} else if (const auto grid = tes->gridCells) {
				for (std::uint32_t x = 0; x < grid->dimension; ++x) {
					for (std::uint32_t y = 0; y < grid->dimension; ++y) {
						if (const auto cell = grid->GetCell(x, y); cell && cell->IsAttached()) {
							attached.push_back(cell);
						}
					}
				}
			}
			for (const auto cell : attached) {
				if (std::ranges::find(s.leftoverCells, cell->GetFormID()) == s.leftoverCells.end()) {
					fresh.push_back(cell);
				}
			}
			s.leftoverCells.clear();
			for (const auto cell : attached) {
				s.leftoverCells.push_back(cell->GetFormID());
			}
			const bool whole = s.leftoverScanDue;
			s.leftoverScanDue = false;
			if (!whole && fresh.empty()) {
				return;
			}

			const double        t0 = Platform::NowSeconds();
			const auto          bikeRef = CrateRef();
			const std::uint32_t bikeID = bikeRef ? bikeRef->GetFormID() : s.savedBikeID;
			const RE::TESForm*  bike = dh->LookupForm(0x801, Cfg().splitPlugin);
			const RE::TESForm*  oldBike = dh->LookupForm(0x800, Cfg().splitPlugin);
			std::size_t         created = 0, notReleased = 0;  // deleted earlier and still here: the game's clean-up skipped it
			std::vector<RE::NiPointer<RE::TESObjectREFR>> found;  // held, and handled after the game's locks are let go
			if (whole) {
				const auto& [forms, lock] = RE::TESForm::GetAllForms();
				const RE::BSAutoReadLock l{ lock };
				if (forms) {
					for (const auto& [id, form] : *forms) {
						if ((id >> 24) != 0xFF || !form) {
							continue;
						}
						++created;
						const auto ref = form->IsReference();
						if (!ref) {
							continue;
						}
						if (IsLeftover(ref, bikeID, bike, oldBike)) {
							found.emplace_back(ref);
						} else if (const RE::TESForm* base = ref->GetObjectReference(); base && ref->IsDeleted() && (base == bike || base == oldBike)) {
							++notReleased;
						}
					}
				}
			} else {
				for (const auto cell : fresh) {
					cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
						if (IsLeftover(a_ref, bikeID, bike, oldBike)) {
							found.emplace_back(a_ref);
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
			}
			const double t1 = Platform::NowSeconds();
			int          atOnce = 0, atLoad = 0, visible = 0;
			std::string  ids;
			for (const auto& ref : found) {
				visible += ref->IsDisabled() ? 0 : 1;
				const bool persistent = IsPersistentRef(ref.get());
				++(persistent ? atLoad : atOnce);
				ids += std::format(" {:08X}{}", ref->GetFormID(), persistent ? "p" : "");
				DeleteForGood(ref.get());
			}
			if (whole || !found.empty()) {
				REX::INFO("old bikes {}: {} found ({} still visible), bike in use {:08X}; {} out of the save now, {} persistent (p), which the game releases at the next load; {:.1f} ms to look, {:.1f} ms to delete{}{}",
					whole ? std::format("after the load, {} created objects in memory, {} deleted earlier but still there", created, notReleased) : std::format("in {} newly attached cell(s)", fresh.size()),
					found.size(), visible, bikeID, atOnce, atLoad, (t1 - t0) * 1000.0, (Platform::NowSeconds() - t1) * 1000.0,
					found.empty() ? "" : ":", ids);
			}
		}

		// Build 19: bringing it while waiting would make a second bike
		void SayBikeIsWhereItWasLeft(const char* a_key)
		{
			REX::INFO("{}: the bike from the save isn't loaded yet; no new bike made", a_key);
			RE::SendHUDMessage::ShowHUDMessage("Your motorcycle is where you left it", nullptr, false, false);
		}

		// ------------------------------------------------------------------ camera / riding

		RE::PlayerCamera* Camera() { return RE::PlayerCamera::GetSingleton(); }

		// The plugin's animations are idles in Roadworthy.esp, played the way scripts play idles.
		enum class Idle : RE::TESFormID { kWork = 0x806, kTurn = 0x807, kUp = 0x808, kCore = 0x809, kDown = 0x848 };

		RE::TESIdleForm* FindIdle(Idle a_which)
		{
			const auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESIdleForm>(std::to_underlying(a_which), Cfg().splitPlugin) : nullptr;
		}

		// goes to the body that's being shown: hers, or only her arms in first person
		bool PlayIdle(Idle a_which)
		{
			const auto player = Player();
			const auto idle = FindIdle(a_which);
			return idle && player->currentProcess && player->currentProcess->PlayIdle(*player, idle, nullptr);
		}

		// the animation has hold of her: the game's own name for it
		bool AnimationDriven()
		{
			static const RE::BSFixedString name{ "bAnimationDriven" };
			bool                           on = false;
			return Player()->GetGraphVariableImplBool(name, on) && on;
		}

		// the view from outside, for kneeling at the bike (build 50); RestoreCamera goes back to first person afterwards.
		// Since build 79 getting on keeps the view she is in.
		void EnterThirdPerson()
		{
			auto& s = S();
			s.switchedToThirdPerson = false;
			const auto cam = Camera();
			if (!cam) {
				return;
			}
			if (cam->QCameraEquals(RE::CameraState::kFirstPerson)) {
				auto third = cam->GetState(RE::CameraState::k3rdPerson);
				if (third) {
					cam->SetState(third.get());
					s.switchedToThirdPerson = true;
					REX::INFO("camera: switched first person -> third person");
				}
			}
		}

		void RestoreCamera()
		{
			StopInsert(true);  // she gets off, or the bike is gone, while a core is going in
			auto&      s = S();
			const auto cam = Camera();
			if (!cam || !s.switchedToThirdPerson) {
				return;
			}
			s.switchedToThirdPerson = false;
			auto first = cam->GetState(RE::CameraState::kFirstPerson);
			if (first) {
				cam->SetState(first.get());
				REX::INFO("camera: restored first person");
			}
		}

		Vec3 SeatPosition()
		{
			const auto& cfg = Cfg();
			const Mat3  R = BodyRotation(S().vehicle.RenderRotation());
			return S().vehicle.RenderPosition() + R * Vec3{ 0, cfg.seatOffsetY, cfg.seatHeight };
		}

		// A free spot next to the crate: ground under it, and a clear line from the seat. Build 158: not where a_taken stands (the passenger gets
		// off on another side than she does).
		bool FindDismountSpot(Vec3& a_out, const Vec3* a_taken = nullptr)
		{
			const auto& st = S().vehicle.State();
			const Mat3  R = BodyRotation(st.rot);
			const Vec3  right = Vec3{ R.Col(0).x, R.Col(0).y, 0 }.Normalized();
			const Vec3  fwd = Vec3{ R.Col(1).x, R.Col(1).y, 0 }.Normalized();
			const float side = Cfg().width * 0.5f + 0.8f;
			const float end = Cfg().length * 0.5f + 0.8f;
			const Vec3  candidates[] = { st.pos - right * side, st.pos + right * side, st.pos - fwd * end, st.pos + fwd * end,
                 st.pos - right * (side + 1.0f), st.pos + right * (side + 1.0f) };

			const Vec3 eye = st.pos + Vec3{ 0, 0, 1.0f };
			for (const auto& c : candidates) {
				if (a_taken && std::hypot(c.x - a_taken->x, c.y - a_taken->y) < 0.9f) {
					continue;
				}
				// line of sight from above the crate to above the spot
				const Vec3 above = c + Vec3{ 0, 0, 1.0f };
				if (CastRay(eye, above).hit.hit) {
					continue;
				}
				// ground below the spot, not too far down or up
				const auto g = CastRay(above + Vec3{ 0, 0, 0.5f }, c - Vec3{ 0, 0, 4.0f });
				// Build 139: water there, too deep for her to stand in: at its surface, as deep in it as the game has her swim, so she
				// swims at once instead of falling in or standing on the bottom. Shallower: she stands on the bottom, as on any ground.
				const float low = g.hit.hit ? g.hit.point.z : st.pos.z - S().vehicle.StandingHeight();
				const float surface = WaterAt({ c.x, c.y, low + 0.05f });
				if (surface > c.z - 4.0f && (!g.hit.hit || surface - g.hit.point.z >= SwimsFrom() * HerHeight())) {
					const Vec3 feet{ c.x, c.y, surface - (SwimsFrom() + kDeeper) * HerHeight() };
					if (CastRay(feet + Vec3{ 0, 0, 0.1f }, feet + Vec3{ 0, 0, 1.9f }).hit.hit) {
						continue;
					}
					a_out = feet;
					return true;
				}
				if (!g.hit.hit || g.hit.normal.z < 0.6f) {
					continue;
				}
				// headroom: nothing between the ground and 1.9 m above it
				const Vec3 ground = g.hit.point;
				if (CastRay(ground + Vec3{ 0, 0, 0.1f }, ground + Vec3{ 0, 0, 1.9f }).hit.hit) {
					continue;
				}
				a_out = ground + Vec3{ 0, 0, 0.05f };
				return true;
			}
			return false;
		}

		// build 158: how the passenger gets off
		enum class Off
		{
			kBeside,  // beside the bike, on another side than she
			kThere,   // where they sit: they land on their feet
			kAsIs     // the game has put them somewhere else
		};
		void PassengerOff(const char* a_why, Off a_how, const Vec3* a_her = nullptr);
		void ForgetPassenger(const char* a_why);
		std::atomic<RE::Actor*> g_passenger{ nullptr };  // who the game is told not to update (UpdatedAskHook); only compared

		// she's put on the seat: the ride starts
		void GetOn()
		{
			auto& s = S();
			// her weapon still out after Mount's wait (kWeaponAwayWaitSec passed, or it came out again): put away on the bike, as
			// getting on did with it out up to build 88 (with it drawn the camera can't orbit)
			if (const auto pc = Player(); pc && Cfg().holsterOnMount && pc->GetWeaponMagicDrawn()) {
				pc->DrawWeaponMagicHands(false);
				REX::INFO("mount: weapon was drawn, holstering it");
			}
			s.getOff = {};
			s.injector.Reset();  // build 226
			s.pump.Reset();
			REX::INFO("distance: {:.2f} miles ridden so far", Distance::Miles());  // build 225
			GameKeys::Learn();       // build 152
			s.padMost = {};          // build 191
			TakeOffPhysicsStep();  // build 85: before anything puts her on the seat
			s.riding = true;
			s.lastSeatValid = false;  // build 81c: a seat from an earlier ride (ended other than by getting off) isn't this one's
			s.lost.Found();           // build 145: she can get on, so it isn't lost (a save from before a higher DeepM)
			s.water = {};             // build 139: nor is the depth the bike was last seen in; this frame's step measures it
			s.track.Clear();          // build 177
			if (BikeDepth() <= Cfg().waterEngineFromM) {
				s.engineWater = {};  // build 142: parked out of the water it has dried
			}
			s.mountedAt = Platform::NowSeconds();
			if (!Quest::GivesTape()) {
				Holotape::GiveOnce();  // build 129: with the quest, it's the reward once a core is in
			}
			Recorder::Clear();
			g_seatedAnswers.store(0, std::memory_order_relaxed);  // build 83: the ride line counts this ride's answers
			g_footSeatedAnswers.store(0, std::memory_order_relaxed);  // build 92: likewise
			g_fadeAsks.store(0, std::memory_order_relaxed);           // build 99: likewise
			g_fadeAsksInside.store(0, std::memory_order_relaxed);
			s.mount = {};
			if (!StartMountMove(ToMetres(Player()->data.location))) {  // build 179: with the movement, once she sits
				TryInsertCore("getting on");  // a core goes in seen through her own eyes, from whichever view she is in
			}
			s.cam = {};
			s.awake = true;
			s.restTime = 0.0f;
			s.playerHeading = PlayerYaw();
			s.lastInputBits = -1;
			BlockPlayerInput(true);
			const auto cam = Camera();
			REX::INFO("mounted, seen {}", cam && cam->QCameraEquals(RE::CameraState::kFirstPerson) ? "through her own eyes" : "from outside");  // build 79: the view she is in
		}

		// Build 89: getting on with her weapon out (drawn, or already going away: GetWeaponMagicDrawn is weaponState >= kDrawn)
		// puts it away first and gets on once it's away, as kneeling at the bike does (build 49). Up to build 88 she was put on the
		// seat in the same frame and the put-away played on the bike, the weapon in her hand for about a second (Arli: "which I feel
		// like is worse"). A weapon still coming out (kWantToDraw, kDrawing) isn't waited for: she gets on at once and the draw
		// finishes on the bike, as before (Arli: "I'm actually okay with that").
		constexpr double kWeaponAwayWaitSec = 2.5;  // as kneeling's wait; past it she gets on anyway, as up to build 88

		void Mount()
		{
			auto& s = S();
			if (s.mountWait.on) {
				return;  // already putting her weapon away to get on
			}
			s.shake.pad = Cfg().useGamepad && GameKeys::Pad().connected && !GameKeys::Down(GameKeys::kActivate);  // build 198: which of the two she gets on with
			// build 67, Arli: not in power armor (Modify stays possible in it)
			if (RE::PowerArmor::PlayerInPowerArmor()) {
				REX::INFO("not getting on: she's in power armor");
				RE::SendHUDMessage::ShowHUDMessage("Can't ride in power armor", nullptr, false, false);
				return;
			}
			// build 139: not where the water would take her off again at once
			if (const float deep = BikeDepth(); deep > Cfg().waterDeepM - 0.05f) {
				REX::INFO("not getting on: the bike is {:.2f} m deep in water", deep);
				TellTooDeep();
				return;
			}
			if (const auto pc = Player(); pc && Cfg().holsterOnMount && pc->GetWeaponMagicDrawn()) {
				pc->DrawWeaponMagicHands(false);
				++s.holstered;
				s.mountWait = { true, Platform::NowSeconds() };
				REX::INFO("getting on: her weapon is out, putting it away first");
				return;
			}
			GetOn();
		}

		bool MenuBlocksKeys();
		bool ConversationOpen();

		// each frame while her weapon goes away before getting on (build 89)
		void UpdateMountWait()
		{
			auto&      s = S();
			auto&      w = s.mountWait;
			const auto pc = Player();
			if (!w.on) {
				return;
			}
			const double passed = Platform::NowSeconds() - w.since;
			const char*  why = nullptr;
			if (s.riding) {
				why = "she's on already";
			} else if (!pc || pc->IsDead(false)) {
				why = "she died";
			} else if (!CrateRef() || s.waitingFor3D) {
				why = "the bike isn't there";
			} else if ((s.vehicle.State().pos - ToMetres(pc->data.location)).Length() > Cfg().mountDistance) {
				why = "she went out of reach";
			} else if (MenuBlocksKeys() || ConversationOpen()) {
				why = "the Pip-Boy, the console or a conversation opened";
			}
			if (why) {
				REX::INFO("getting on: not, {} while her weapon was going away ({:.0f} ms)", why, passed * 1000.0);
				w = {};
				return;
			}
			const bool away = pc->weaponState == RE::WEAPON_STATE::kSheathed;
			if (!away && passed < kWeaponAwayWaitSec) {
				return;
			}
			if (away) {
				REX::INFO("getting on: her weapon is away after {:.0f} ms", passed * 1000.0);
			} else {
				REX::WARN("getting on: her weapon still isn't away after {:.1f} s (weapon state {}), getting on anyway", passed, static_cast<int>(pc->weaponState));
			}
			w = {};
			GetOn();
		}

		// a_at: where she stands (build 181: where the movement of getting off has brought her); without it a free spot is looked for
		void Dismount(const char* a_why, const Vec3* a_at = nullptr)
		{
			auto& s = S();
			if (!s.riding) {
				BlockPlayerInput(false);
				return;
			}
			s.riding = false;
			s.lastSeatValid = false;
			s.lastDismount = Platform::NowSeconds();
			if (s.noCollisionRef) {
				if (const auto ref = CrateRef(); ref && ref->GetFormID() == s.noCollisionRef) {
					SetBikeCollision(ref, true);
				}
				s.noCollisionRef = 0;
			}

			Vec3 spot;
			if (a_at) {
				Player()->SetPosition(ToGame(*a_at), true);
				REX::INFO("dismounted ({}) where the movement ends, at ({:.1f}, {:.1f}, {:.1f}) m", a_why, a_at->x, a_at->y, a_at->z);
			} else if (FindDismountSpot(spot)) {
				Player()->SetPosition(ToGame(spot), true);
				REX::INFO("dismounted ({}) beside the crate at ({:.1f}, {:.1f}, {:.1f}) m", a_why, spot.x, spot.y, spot.z);
			} else {
				// no clear spot: leave the player standing on the crate
				const Vec3 top = S().vehicle.State().pos + Vec3{ 0, 0, Cfg().height * 0.5f + 0.1f };
				Player()->SetPosition(ToGame(top), true);
				REX::WARN("dismounted ({}): no clear spot beside the crate, left the player on top", a_why);
			}
			PutControllerWhereSheIs(a_why);  // build 84
			ForgetFeetFromTheSeat(a_why);    // build 183
			PassengerOff(a_why, Off::kBeside);  // build 158
			BlockPlayerInput(false);
			RestoreCamera();
			REX::INFO("wear: left when she got off: {}", BikeWear::Conditions());
		}

		// Build 81c: the ride taken from her by the game, not by getting off: she died, or she was moved (a teleport: the console's
		// coc, a script's or a quest's MoveTo) into another place or far from the seat. Up to build 81 the ride went on: she was put
		// back on the seat every frame at the bike's coordinates, in the new place (in an interior, the void), and the bike made
		// again there once its old cell had unloaded; a dead body was held on the seat against its ragdoll. Now the ride ends where
		// she is, as the game has her: her controls back, nothing placed. The bike stays where it was. True if it ended.
		constexpr float kMovedAwayM = 20.0f;  // between two of our placements the game moves her by a few cm (the logs' playerDrift)
		bool EndRideIfTaken(RE::TESObjectREFR* a_bike, const char* a_when)
		{
			auto&      s = S();
			const auto player = Player();
			if (!s.riding || !player || !a_bike) {
				return false;
			}
			const bool  dead = player->IsDead(false);
			const char* why = dead ? "she died" : nullptr;
			std::string detail;
			if (!why) {
				// where a cell is: its worldspace outside, the cell itself inside
				const auto place = [](RE::TESObjectCELL* a_cell) -> const void* {
					return !a_cell ? nullptr : a_cell->IsInterior() ? static_cast<const void*>(a_cell) : static_cast<const void*>(a_cell->worldSpace);
				};
				const auto herCell = player->GetParentCell();
				const auto bikeCell = a_bike->GetParentCell();
				if (place(herCell) && place(bikeCell) && place(herCell) != place(bikeCell)) {
					why = "the game moved her to another place";
					detail = std::format(": she is in cell {:08X}{}, the bike in {:08X}{}", herCell->GetFormID(), herCell->IsInterior() ? " (inside)" : "",
						bikeCell->GetFormID(), bikeCell->IsInterior() ? " (inside)" : "");
				} else if (s.lastSeatValid) {
					if (const float d = (ToMetres(player->data.location) - s.lastSeat).Length(); d > kMovedAwayM) {
						why = "the game moved her far from the seat";
						detail = std::format(": {:.0f} m from where she was put", d);
					}
				}
			}
			if (!why) {
				return false;
			}
			s.riding = false;
			s.lastSeatValid = false;
			s.lastDismount = Platform::NowSeconds();
			// away from the bike: its collision back on, as getting off does. Under her dead body it stays off (switched on with her
			// ragdoll inside it, the physics would throw her out): a load sees to it (build 67), or her next ride's getting off
			if (!dead && s.noCollisionRef) {
				if (a_bike->GetFormID() == s.noCollisionRef) {
					SetBikeCollision(a_bike, true);
				}
				s.noCollisionRef = 0;
			}
			BlockPlayerInput(false);
			PassengerOff(why, Off::kThere);  // build 158
			if (dead) {
				StopInsert(false);  // the view and her animation are the game's now
			} else {
				PutControllerWhereSheIs(why);  // build 84: where the game has her
				ForgetFeetFromTheSeat(why);    // build 183
				RestoreCamera();
			}
			REX::WARN("the ride ended without getting off ({}{}, {}): she stays where the game has her, the bike where it was{}", why, detail, a_when,
				dead ? "; its collision stays off until a load or her next ride" : "");
			return true;
		}

		// Builds 177 and 178 (DoorTrack.h): one of the game's automatic doors takes her off the bike. Within 5 m of such a door (times its marker's size) the game fades
		// out (46BF80, ID 2198702) and then notes the door in the player (forceActivateRef; 46F1F0, ID 2198764); her next update activates it for her, which queues
		// her move (queuedTargetLoc, with 46B830, ID 2198697, to be called for the door once she's there). Looked for right before that update, the screen dark: the ride
		// ends as if she had parked in front of the door and walked in, and the door then takes her on foot. The fade ends on another thread, so the note may also
		// come and go within one update: then the queued move tells it, right after (a_when is for the log). Otherwise the ride would go on until she's gone and
		// the bike be left where it has got to by then, behind the door's marker, where nobody gets to it without being taken in again. Only read from the game.
		// True if the ride ended. In build 177 no door was ever noted: while riding, these doors were off (AutoDoorAskHook).
		static_assert(offsetof(RE::PlayerCharacter, queuedTargetLoc) == 0x8E8 && offsetof(RE::PlayerCharacter, forceActivateRef) == 0xA58 && offsetof(RE::DoorTeleportData, position) == 0x0C);
		bool LeaveBikeAtDoor(RE::TESObjectREFR* a_bike, const char* a_when)
		{
			auto&      s = S();
			const auto player = Player();
			if (!s.riding || !player || !a_bike) {
				return false;
			}
			RE::NiPointer<RE::TESObjectREFR> door = player->forceActivateRef.get();
			if (!door) {
				static REL::Relocation<std::uintptr_t> throughDoor{ REL::ID(2198697) };
				const auto&                            going = player->queuedTargetLoc;
				if (!going.isValid || reinterpret_cast<std::uintptr_t>(going.arrivalFunc) != throughDoor.address() || !going.arrivalFuncData) {
					return false;  // nothing, or moved by something else (fast travel, a script): the bike stays where it is (EndRideIfTaken)
				}
				door.reset(static_cast<RE::TESObjectREFR*>(going.arrivalFuncData));
			}
			const auto extra = door->extraList ? door->extraList->GetByType<RE::ExtraTeleport>() : nullptr;
			if (!extra || !extra->teleportData) {
				REX::INFO("automatic door {:08X} ({}): it leads nowhere, she rides on", door->GetFormID(), a_when);
				return false;
			}
			// where she comes out of it again: the other door's data say it
			const RE::NiPointer<RE::TESObjectREFR> other = extra->teleportData->linkedDoor.get();
			const auto                             back = other && other->extraList ? other->extraList->GetByType<RE::ExtraTeleport>() : nullptr;
			const bool                             outKnown = back && back->teleportData;
			const Vec3                             out = outKnown ? ToMetres(back->teleportData->position) : Vec3{};
			const Vec3                             at = ToMetres(door->data.location);
			const Vec3                             was = s.vehicle.State().pos;

			const double  t0 = Platform::NowSeconds();
			const auto    places = s.track.Places(at, outKnown ? &out : nullptr);
			Moto::Vehicle stands = s.vehicle;
			int           tried = 0;
			const bool    found = DoorTrack::Choose(places, stands, MakeRayFn(), [](const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max) {
				return NearSolids(a_centre, a_radius, a_points, a_max);
			}, tried);
			const double  ms = (Platform::NowSeconds() - t0) * 1000.0;
			if (found) {
				s.vehicle.ResetTo(stands.State().pos, stands.State().rot);
				if (ApplyTransform(a_bike, s.vehicle.RenderPosition(), s.vehicle.RenderRotation())) {
					PropagateParts();
				}
				std::string detail;
				if (const char* why = CellProblem(a_bike, s.vehicle.State().pos, detail)) {
					MoveBikeToItsCell(a_bike, why, detail, Platform::NowSeconds());  // now: its area may be let go of right after this
				}
			}
			const Vec3 p = s.vehicle.State().pos;
			REX::INFO("automatic door {:08X} at ({:.1f}, {:.1f}, {:.1f}) m takes her ({}): the bike was at ({:.1f}, {:.1f}, {:.1f}), {:.1f} m from it, and is {} at ({:.1f}, {:.1f}, {:.1f}), {:.1f} m from it{}; "
					  "{} of the ride's last {} places in question, {} tried, {:.1f} ms",
				door->GetFormID(), at.x, at.y, at.z, a_when, was.x, was.y, was.z, (was - at).Length(), found ? "left in front of it" : "left where it is, no place was found,", p.x, p.y, p.z, (p - at).Length(),
				outKnown ? std::format(" and {:.1f} m from where she comes out", (p - out).Length()) : "", places.size(), s.track.Size(), tried, ms);
			Dismount("an automatic door takes her");
			RememberPlacement();
			return true;
		}

		// the player's character controller (her capsule in the physics world), or null
		RE::bhkCharacterController* PlayerCharController()
		{
			const auto player = Player();
			const auto proc = player ? player->currentProcess : nullptr;
			const auto mh = proc ? proc->middleHigh : nullptr;
			return mh ? mh->charController.get() : nullptr;
		}

		// Build 85: getting on, she is taken off the physics step at once, as Actor::Move's seated path takes her off it in every frame
		// of the ride (CC7FB0, ID 2230963, called with her controller as Move calls it: nothing if she is off already; it holds the
		// physics world's lock while it works). The plugin gets her on in its frame step, after the game's player update, and puts her
		// on the seat in that same step; Move only takes her off in its next call, so one physics step could still treat her as
		// standing on the seat: nothing holding her up (the bike is not solid for her) and its 1 m look below the seat missing the
		// ground where it dips a little. She was then "in the air" for the whole ride and fell as she got off (build 84 Run 1, rides
		// 3-6; 83b Run 1, ride 4). Only with build 83's hold: without it Move signs her back up every frame. Once, at getting on.
		void TakeOffPhysicsStep()
		{
			if (!g_seatedHook) {
				return;
			}
			const auto cc = PlayerCharController();
			if (!cc) {
				REX::WARN("getting on: no character controller to take off the physics step");
				return;
			}
			const bool before = cc->HasPhysicsStepSubscriptionsImpl();
			using takeOff_t = void (*)(RE::bhkCharacterController*);
			static REL::Relocation<takeOff_t> takeOff{ REL::ID(2230963) };
			takeOff(cc);
			REX::INFO("getting on: her controller taken off the physics step at once, as the game's seated move does in each frame of the ride "
					  "(signed up before: {}, after: {})",
				before ? "yes" : "no", cc->HasPhysicsStepSubscriptionsImpl() ? "yes" : "no");
		}

		// Build 84: the end of a ride, as the game ends a passenger's ride in a vertibird (PassengerInteraction's end, 984E80, ID 2219361):
		// her controller put where she is, with what the last physics step left dropped, by the game's own task (TaskQueueInterface task
		// 0x2A through C48EC0, ID 2229245, with its flag: the controller at her location, velocity 0, fall start and flag 0x80 cleared,
		// flag 0x20000 off, then ClearPreviousStepCachedData). Held as seated (build 83) her own physics step doesn't run, so the predicted
		// position it keeps (controller +0x450) stays where she got on, and Actor::SetPosition doesn't drop it: at getting off the game
		// read it once and put her back where the ride began for a frame, and the loaded area moved there and back (build 83b Run 1).
		// Once, when a ride ends with her alive in the game. C48EC0 runs the task at once only on the thread working through the game's
		// task queue (MessageQueueProcessTask C45150 keeps its id at 32FF800 while it works); from the plugin's frame it is queued and
		// runs when the game next works through its queue (build 84 Run 1; build 85 Test 2 logged when, in the getting-off watch
		// that build 102 took out).
		void PutControllerWhereSheIs(const char* a_when)
		{
			const auto player = Player();
			const auto cc = PlayerCharController();
			const auto queue = RE::TaskQueueInterface::GetSingleton();
			if (!player || !cc || !queue) {
				REX::WARN("end of the ride ({}): her controller not put where she is (no {})", a_when, !player ? "player" : !cc ? "controller" : "task queue");
				return;
			}
			using warp_t = void (*)(RE::TaskQueueInterface*, RE::Actor*, bool);
			static REL::Relocation<warp_t> warp{ REL::ID(2229245) };
			warp(queue, player, true);
			if (const auto& most = S().padMost; most.left || most.right || most.stick > 0.0f) {  // build 191
				REX::INFO("controller: on this ride the left trigger got to {:.0f} %, the right one to {:.0f} %, the stick to {:.0f} % aside", most.left / 2.55f, most.right / 2.55f, most.stick * 100.0f);
			}
			REX::INFO("end of the ride ({}): her controller put where she is, the last physics step's data dropped (the game's own step that ends "
					  "a vertibird passenger's ride, queued by the game)",
				a_when);
		}

		// Build 183. The game's foot placement on the ground (foot IK) keeps in her third-person animation graph how far she has to go up or down for
		// her feet to meet the ground, and E1BE80 adds that to her place once a frame, one frame late. While she rides it isn't added (build 92), but
		// it stays there from the moment she left the ground; so after a ride seen from outside all the way it moved her down by it in the first frame
		// on the ground (up to 14 cm), and she came up again in 0.15 s. The game throws it away itself at every change of view (D79530: the switch
		// for all her graphs, D83D20, off in first person, on in third). The same is done here, once, as the ride ends: off, then as the game has it
		// for the view she is in. The switch takes the lock her animation's update takes.
		void ForgetFeetFromTheSeat(const char* a_when)
		{
			RE::BSTSmartPointer<RE::BSAnimationGraphManager> graphs;
			const auto                                       player = Player();
			if (!player || !player->GetAnimationGraphManagerImpl(graphs) || !graphs) {
				REX::WARN("end of the ride ({}): the game's foot placement not started afresh (no animation graphs)", a_when);
				return;
			}
			const bool firstPerson = graphs->activeGraph == 1;
			float      left = 0.0f;  // for the log: what it would have moved her by
			if (!firstPerson && !graphs->graph.empty() && graphs->graph[0]) {
				if (const auto driver = *reinterpret_cast<const std::byte* const*>(reinterpret_cast<const std::byte*>(graphs->graph[0].get()) + 0x220)) {
					left = *reinterpret_cast<const float*>(driver + 0x68);  // hkbFootIkDriver's vertical offset
				}
			}
			struct Off
			{
				const bool* off;
			};
			using switch_t = void (*)(RE::BSAnimationGraphManager*, const Off*);
			static REL::Relocation<switch_t> footPlacementOff{ REL::ID(2233324) };
			const bool                       off = true;
			const Off                        away{ &off }, asTheViewHasIt{ &firstPerson };
			footPlacementOff(graphs.get(), &away);
			footPlacementOff(graphs.get(), &asTheViewHasIt);
			REX::INFO("end of the ride ({}): the game's foot placement started afresh, {}", a_when,
				firstPerson ? std::string("off as always in first person") : std::format("{:+.1f} units left over from the seat thrown away", left));
		}

		// the bike's own collision (the tank and handlebars) shoved the player's capsule around while riding
		void SetBikeCollision(RE::TESObjectREFR* a_ref, bool a_solid)
		{
			auto& s = S();
			const auto root = a_ref ? a_ref->Get3D() : nullptr;
			const auto obj = root ? netimmerse_cast<RE::bhkNPCollisionObject*>(root->collisionObject.get()) : nullptr;
			if (!obj) {
				if (!a_solid) {
					s.noCollisionRef = a_ref ? a_ref->GetFormID() : 0;  // nothing to switch off; don't retry every frame
					s.noCollisionBody = 0xFFFFFFFF;
					REX::INFO("bike has no collision object to switch off");
				}
				return;
			}
			const auto body = obj->GetBody();
			if (!body) {
				return;
			}
			std::uint32_t filter = body->m_collisionFilterInfo;
			if (!a_solid) {
				s.savedFilter = filter;
				filter |= RE::CFilter::Flags::kNoCollision;
				s.noCollisionRef = a_ref->GetFormID();
				s.noCollisionBody = body->m_id.m_value;
			} else {
				filter &= ~static_cast<std::uint32_t>(RE::CFilter::Flags::kNoCollision);
				s.noCollisionRef = 0;
			}
			RE::CFilter cf;
			std::memcpy(&cf, &filter, sizeof(filter));
			obj->SetCollisionFilterInfo(cf);
			REX::INFO("bike collision {} (ref {:08X}, body {} {}, filter {:08X})", a_solid ? "on" : "off while riding", a_ref->GetFormID(),
				body->m_id.m_value, MotionName(body), filter);
		}

		// the body's motion type, from its flags (hknpBody::m_flags: 1 static, 2 dynamic, 4 keyframed)
		const char* MotionName(const RE::hknpBody* a_body)
		{
			if (!a_body) {
				return "not in the physics world";
			}
			const auto f = a_body->m_flags.underlying();
			return f & 0x4 ? "keyframed" : f & 0x2 ? "dynamic" : f & 0x1 ? "static" : "of unknown motion";
		}

		// Build 11. The split mesh keeps the collision of the vanilla Motorcycle_Dirty.nif, which is also the moveable
		// static Motorcycle01 (MSTT): a dynamic Havok body. As our STAT (up to build 8) the game held it fixed; as our
		// ACTI (since build 9) the game simulates it, so with its collision off while riding it fell under gravity and
		// dragged the bike's 3D down every frame (10c log: its speed grew at 9.8 m/s2 up to Havok's 200 m/s cap).
		// Only this plugin moves the bike, so its body is made keyframed: no gravity, still solid to everything else.
		// Done once for each new 3D or body and only to a dynamic body; nothing is put back per frame.
		void UpdateBodyMotion(RE::TESObjectREFR* a_ref)
		{
			auto&      bm = S().bodyMotion;
			const auto root = a_ref->Get3D();
			if (!root) {
				return;
			}
			if (root != bm.root) {
				bm = {};
				bm.root = root;
			}
			const auto obj = netimmerse_cast<RE::bhkNPCollisionObject*>(root->collisionObject.get());
			if (!obj) {
				if (!bm.noCollisionLogged) {
					bm.noCollisionLogged = true;
					REX::INFO("bike body: the bike's 3D has no collision object (nothing to make keyframed)");
				}
				return;
			}
			const auto body = obj->GetBody();
			if (!body) {
				++bm.waitFrames;  // not in the physics world yet
				return;
			}
			const std::uint32_t id = body->m_id.m_value;
			if (bm.handled && id == bm.bodyId) {
				return;
			}
			const bool newBody = bm.handled;  // same 3D, but the game made a new body for it
			bm.handled = true;
			bm.bodyId = id;

			// Build 67: a save loaded while she rides can bring the same bike back with its 3D and body as they were, its
			// collision still off from riding: nothing could touch, use or hit it.
			if (!S().riding && body->m_collisionFilterInfo & RE::CFilter::Flags::kNoCollision) {
				SetBikeCollision(a_ref, true);
			}
			if (!Cfg().keyframedBody) {
				return;
			}

			int bodies = -1, constraints = -1;
			if (const auto sys = obj->system.get(); sys && sys->systemData.get()) {
				bodies = sys->systemData->m_bodyCinfos.size();
				constraints = sys->systemData->m_constraintCinfos.size();
			}
			const auto before = body->m_flags.underlying();
			if (!(before & 0x2)) {
				REX::INFO("bike body: {} already (flags 0x{:X}, body {}, physics system {} bodies / {} constraints), left as it is{}",
					MotionName(body), before, id, bodies, constraints, newBody ? "; new body for the same 3D" : "");
				return;
			}
			obj->SetMotionType(RE::hknpMotionPropertiesId::Preset::kKeyframed);
			const auto after = obj->GetBody();
			const auto afterFlags = after ? after->m_flags.underlying() : 0;
			REX::INFO("bike body: dynamic -> {} (flags 0x{:X} -> 0x{:X}, body {}, physics system {} bodies / {} constraints, "
					  "{} frames after the 3D appeared){}",
				MotionName(after), before, afterFlags, id, bodies, constraints, bm.waitFrames, newBody ? "; new body for the same 3D" : "");
			if (!(afterFlags & 0x4)) {
				REX::WARN("bike body: still not keyframed after SetMotionType");
			}
		}

		// keeps the character controller from building up fall speed or sliding between our placements.
		// Build 94: not while she rides held as seated (build 83's hold, with her controller off the physics step since build 85).
		// Then the game's own SetPosition has just set her speed 0 (under the physics world's lock) and her fall start 0, "not
		// falling", and the seated move sets her speed 0 every frame; her fall time is only raised in the physics step. Written
		// here, the fall start (her height) only turned the game's "not falling" into "a fall began here", read by nothing before
		// getting off clears it (PROGRESS.md, Engine research, "What the seated hold leaves for the old placement patches").
		// Still run with [Ride] HoldAsSeated=0 (riding as before build 83) and at the kneeling spot (on foot).
		void QuietCharController()
		{
			if (S().riding && g_seatedHook) {
				return;
			}
			const auto player = Player();
			const auto proc = player ? player->currentProcess : nullptr;
			const auto mh = proc ? proc->middleHigh : nullptr;
			const auto cc = mh ? mh->charController.get() : nullptr;
			if (!cc) {
				return;
			}
			cc->SetLinearVelocityImpl(RE::hkVector4f{ 0.0f, 0.0f, 0.0f, 0.0f });
			cc->fallTime = 0.0f;
			cc->fallStartHeight = player->data.location.z;
		}

		void PlacePlayerAtSeat(const Vec3& a_seat)
		{
			Player()->SetPosition(ToGame(a_seat), true);
			QuietCharController();
			S().lastSeat = a_seat;
			S().lastSeatValid = true;
		}

		void AttachPlayer(float a_dt)
		{
			auto&      s = S();
			const auto player = Player();
			const Vec3 seat = SeatPosition();
			if (s.lastSeatValid) {
				// how far the game moved the player since our last placement (camera jitter diagnosis)
				s.maxDrift = std::max(s.maxDrift, (ToMetres(player->data.location) - s.lastSeat).Length());
			}
			PlacePlayerAtSeat(seat);

			// face the crate heading; the third-person camera follows the player's heading
			const Mat3  R = BodyRotation(s.vehicle.RenderRotation());
			const Vec3  fwd = R.Col(1);
			const float target = std::atan2(fwd.x, fwd.y);
			const float k = 1.0f - std::exp(-Cfg().headingFollow * a_dt);
			s.playerHeading = WrapAngle(s.playerHeading + WrapAngle(target - s.playerHeading) * k);
			player->SetHeading(s.playerHeading);
		}

		// ------------------------------------------------------------------ input

		Moto::DriveInput ReadDriveInput(bool a_allowed)
		{
			const auto&      cfg = Cfg();
			Moto::DriveInput in;
			if (!a_allowed) {
				return in;
			}
			// build 152: the game's own movement keys, as the player has them, and the ini's (the arrows) beside them
			if (GameKeys::Down(GameKeys::kBack) || Platform::KeyDown(cfg.keyBrake)) in.brake = 1.0f;
			in.throttle = GameKeys::Throttle(GameKeys::Down(GameKeys::kForward) || Platform::KeyDown(cfg.keyThrottle), GameKeys::Down(GameKeys::kSprint), in.brake > 0.0f);
			if (GameKeys::Down(GameKeys::kLeft) || Platform::KeyDown(cfg.keyLeft)) in.steer += 1.0f;
			if (GameKeys::Down(GameKeys::kRight) || Platform::KeyDown(cfg.keyRight)) in.steer -= 1.0f;

			in.rearBrake = GameKeys::Down(GameKeys::kJump);  // build 202: the hand brake

			auto&      with = S().shake.pad;  // build 198
			const bool keys = in.throttle > 0.0f || in.brake > 0.0f || in.steer != 0.0f || in.rearBrake;
			with = with && !keys;
			if (cfg.useGamepad) {
				const auto pad = GameKeys::Pad();  // build 191: the game's own
				with = pad.connected && (with || pad.buttons || pad.rightTrigger > 0.0f || pad.leftTrigger > 0.0f || pad.leftX != 0.0f);
				if (pad.connected) {
					auto& most = S().padMost;  // for the log: how far they go on this controller
					most.left = std::max(most.left, pad.rawLeft);
					most.right = std::max(most.right, pad.rawRight);
					most.stick = std::max(most.stick, std::fabs(pad.leftX));
					in.throttle = std::max(in.throttle, pad.rightTrigger);
					in.brake = std::max(in.brake, pad.leftTrigger);
					in.rearBrake = in.rearBrake || GameKeys::PadDown(pad, GameKeys::kJump);
					if (std::fabs(pad.leftX) > std::fabs(in.steer)) {
						in.steer = -pad.leftX;  // stick right = steer right
					}
				}
			}
			return in;
		}

		// Build 247: the bike's directions as the game counts them (RideCamera.h)
		RideCamera::Bike BikeForCamera()
		{
			const auto& v = S().vehicle;
			const Vec3  nose = v.RenderRotation().ToMat3().Col(1), goes = v.Velocity();
			return { std::atan2(nose.x, nose.y), std::atan2(goes.x, goes.y), goes.x * nose.x + goes.y * nose.y, std::hypot(goes.x, goes.y) };
		}

		// The view from outside while it is in use, for Follow and Steer. Its direction is the game's own (freeRotation.x), a direction in the world while
		// her weapon is away. With the game's setting bUseScreenSpaceMovement off it would go by the way she faces: then the view turns with the bike
		// anyway, and both are left alone (c.compass, looked at in ComputeRideCamera each frame).
		RE::ThirdPersonState* ViewFromOutside()
		{
			const auto pc = RE::PlayerCamera::GetSingleton();
			if (!S().riding || !pc || !pc->QCameraEquals(RE::CameraState::k3rdPerson)) {
				return nullptr;
			}
			const auto tps = static_cast<RE::ThirdPersonState*>(pc->currentState.get());
			return S().cam.active && tps->freeRotationEnabled ? tps : nullptr;
		}

		// "Riding Camera: Steer": with the gas on and nothing steering, the bike turns to where the view points
		void SteerByView(Moto::DriveInput& a_input)
		{
			auto&      c = S().cam;
			const auto tps = Holotape::RidingCamera() == RideCamera::Mode::kSteer ? ViewFromOutside() : nullptr;
			if (!tps || !c.compass || a_input.throttle < 0.05f || a_input.brake > 0.0f || a_input.steer != 0.0f) {
				c.steer.Reset();
				return;
			}
			const auto& v = S().vehicle;
			const float heading = BikeForCamera().heading;
			a_input.steer = c.steer.Step(heading, tps->freeRotation.x, -v.State().angVel.z, v.FullTurnRate());
			c.beside = RideCamera::Wrap(heading - tps->freeRotation.x);
			++c.steered;
		}

		bool MenuBlocksKeys()
		{
			const auto ui = RE::UI::GetSingleton();
			if (!ui) {
				return true;
			}
			static const RE::BSFixedString console{ "Console" };
			static const RE::BSFixedString pipboy{ "PipboyMenu" };
			return S().modifyOpen || ui->GetMenuOpen(console) || ui->GetMenuOpen(pipboy);
		}

		// build 82: a conversation with her is on screen (the game's dialogue menu: someone talking to her, a quest's scene)
		bool ConversationOpen()
		{
			const auto                     ui = RE::UI::GetSingleton();
			static const RE::BSFixedString dialogue{ "DialogueMenu" };
			return ui && ui->GetMenuOpen(dialogue);
		}

		// ------------------------------------------------------------------ bringing the bike to her

		// Build 129, agreed with Arli: a motorcycle is made only once she has earned it (the quest's repair). Saves that have one keep it.
		bool NoBikeYet(const char* a_by)
		{
			if (CrateRef() || S().saved.valid || Quest::Earned()) {
				return false;
			}
			REX::INFO("no motorcycle to bring ({}): the quest's isn't repaired yet", a_by);
			RE::SendHUDMessage::ShowHUDMessage("You don't have a motorcycle yet.", nullptr, false, false);
			return true;
		}

		// the game's own count of the days that have passed, its calendar's GameDaysPassed (2E251F looks up the same form)
		float DaysPassed()
		{
			const auto days = RE::TESForm::GetFormByID<RE::TESGlobal>(0x00000039);
			return days ? days->GetValue() : 0.0f;
		}

		bool IsIndoors()
		{
			const auto cell = Player()->GetParentCell();
			return cell && cell->IsInterior();
		}

		// The holotape's "Emergency Recovery" (build 61), from any distance, as the bike may be stuck next to her; the only way to bring it
		// since build 134 (the keys F7 and F8 were for testing). Build 133, Arli's rule: once every 24 hours (build 246: on Survival; else 2), only outdoors; it counts only when the bike there was really was moved.
		void RecoverBike()
		{
			auto&       s = S();
			const float days = DaysPassed();
			const char* no = s.riding ? "Get off the motorcycle first" : IsIndoors() ? "The motorcycle can't be brought into a building" : nullptr;
			if (!no) {  // build 139: nor into water where it couldn't be ridden (the ground in front of her is the bottom now)
				if (s.rayLayer < 0) {
					s.rayLayer = ResolveRayLayer();
				}
				Vec3 p;
				Quat q;
				FrontOfPlayer(s.vehicle.RideHeight(), p, q);
				const float ground = p.z - s.vehicle.RideHeight();
				if (const float deep = WaterAt({ p.x, p.y, ground + 0.05f }) - ground; deep > Cfg().waterDeepM - 0.05f) {
					REX::INFO("emergency recovery: the water in front of her is {:.2f} m deep", deep);
					no = "The motorcycle can't be brought into deep water";
				}
			}
			if (const int left = Holotape::HoursLeft(days); left || no) {
				REX::INFO("emergency recovery: not now: {} ({} h left)", no ? no : "too soon", left);
				RE::SendHUDMessage::ShowHUDMessage(no ? no : "Emergency Recovery isn't ready yet", nullptr, false, false);
				return;
			}
			if (!CrateRef() && s.awaitingSavedBike) {
				SayBikeIsWhereItWasLeft("emergency recovery");
				return;
			}
			if (NoBikeYet("emergency recovery")) {
				return;
			}
			if (s.rayLayer < 0) {
				s.rayLayer = ResolveRayLayer();
			}
			const bool was = CrateRef() != nullptr;
			const bool here = CallBikeOver("emergency recovery");
			if (was && here) {
				Holotape::Recovered(days);
			}
			Holotape::Tell(days, false);
			REX::INFO("emergency recovery: {}, at {:.3f} days; the next one in {} h", !here ? "it can't be brought here" : was ? "done" : "there was no motorcycle, one was made: doesn't count",
				days, Holotape::HoursLeft(days));
			RE::SendHUDMessage::ShowHUDMessage(here ? "Motorcycle recovered" : "The motorcycle can't be brought here", nullptr, false, false);
		}

		// ------------------------------------------------------------------ frame

		void LogSecond(float a_frameDt, int a_steps, const Moto::DriveInput& a_input)
		{
			auto&       s = S();
			const auto& st = s.vehicle.State();
			const auto& vs = s.vehicle.Stats();
			std::string layers;
			for (int i = 0; i < 64; ++i) {
				if (s.rayHitsByLayer[i]) {
					layers += std::format(" L{}:{}", i, s.rayHitsByLayer[i]);
					s.rayHitsByLayer[i] = 0;
				}
			}
			std::string events;
			if (vs.highStartHits) events += std::format(" highStart:{}", vs.highStartHits);
			if (vs.floorPushes) events += std::format(" floor:{}", vs.floorPushes);
			if (vs.walls) events += std::format(" wall:{}", vs.walls);
			if (vs.bumps) events += std::format(" solid:{} (hardest {:.1f} m/s, {:.0f} cm inside)", vs.bumps, vs.maxBump, vs.maxOverlap * 100.0f);
			if (s.solid.queries) events += std::format(" solids: {} looks {} points {:.2f} ms (worst {:.0f} us)", s.solid.queries, s.solid.found, s.solid.time * 1e3, s.solid.worst * 1e6);
			if (s.solid.odd) events += std::format(" ODD:{}", s.solid.odd);
			s.solid.queries = s.solid.found = s.solid.odd = 0;
			s.solid.time = s.solid.worst = 0.0;
			if (const auto ref = CrateRef()) {
				if (!ref->Get3D()) events += " NO-3D";
				else if (ref->Get3D()->GetAppCulled()) events += " APP-CULLED";
				std::string detail;
				if (const char* why = CellProblem(ref, S().vehicle.State().pos, detail)) events += std::format(" CELL: {} ({})", why, detail);
			}
			if (vs.sweepCatches) events += std::format(" sweep:{}", vs.sweepCatches);
			if (vs.lifts) events += std::format(" lift:{}", vs.lifts);
			if (vs.tiltClamps) events += std::format(" tiltClamp:{}", vs.tiltClamps);
			if (s.vehicle.WheelSpin() > 0.0f) events += std::format(" rear tyre spinning {:.0f} km/h", s.vehicle.WheelSpin() * 3.6f);
			if (s.vehicle.HandBrakeOn()) events += std::format(" hand brake (rear wheel {:.0f} % locked)", s.vehicle.RearLocked() * 100.0f);
			if (s.vehicle.HeldWithThrottle()) events += " held on the brake";
			else if (s.vehicle.Burnout() > 0.0f) events += std::format(" braking with the throttle open ({:.0f} % a burnout)", s.vehicle.Burnout() * 100.0f);
			if (s.riding) events += std::format(" playerDrift:{:.0f}cm", s.maxDrift * 100.0f);
			if (s.water.depth > -0.3f) {  // build 139: the water, and what a ray that meets only water says about its surface
				const auto w = CastRayLayer(st.pos + Vec3{ 0, 0, 4.0f }, st.pos - Vec3{ 0, 0, 2.0f }, 30, 1ull << kWaterLayer);
				events += std::format(" water: {:.2f} m deep, surface {:.2f} m (ray: {}), splashes {}+{}, {}", s.water.depth, s.water.surface, w.hit.hit ? std::format("{:.2f}", w.hit.point.z) : "none",
					s.water.wades, s.water.sprays, s.waterSound.active ? std::format("heard: stream -{:.1f} dB, churn -{:.1f} dB, x{:.2f}", s.waterSound.sentAtt[0] / 100.0f, s.waterSound.sentAtt[1] / 100.0f, s.waterSound.sentRate) : "silent");
			}
			if (const auto& w = s.engineWater; w.engine.water > 0.0f) {  // build 142
				events += std::format(" water in the engine: {:.0f} %, sound at pitch {:.2f} (dry {:.2f}), engine at {:.1f} %", 100.0f * w.engine.water, s.sndPitch, RoadPitch(nullptr),
					100.0f - BikeWear::Of(BikeLook::kEngine));
			}
			if (s.riding && g_seatedHook) {  // build 83: how often Move held her as seated this second, and her controller's state (0 on the ground, 2 in the air)
				const auto cc = PlayerCharController();
				events += std::format(" heldSeated:{} ccState:{}", g_seatedAnswers.exchange(0), cc ? static_cast<int>(cc->context.m_currentState) : -1);
				if (g_footSeatedHook) {
					events += std::format(" footSeated:{}", g_footSeatedAnswers.exchange(0));  // build 92: the foot placement's question answered "seated"
				}
			}
			if (s.riding && g_fadeAskHook) {  // build 99: the camera's question whether its spot is inside her, answered no; how often the game's own test said inside
				events += std::format(" cameraInsideAsked:{} inside:{}", g_fadeAsks.exchange(0), g_fadeAsksInside.exchange(0));
			}
			if (s.riding) {  // her controller signed up for physics steps or not (build 83b; a plain read since build 102)
				const auto cc = PlayerCharController();
				events += cc ? std::format(" ccSteps:{}", cc->HasPhysicsStepSubscriptionsImpl() ? 1 : 0) : std::string(" cc:none");
			}
			if (s.skippedDouble) events += std::format(" doublePlayerUpdates:{}", s.skippedDouble);
			s.skippedDouble = 0;
			if (s.rayTriggersPassed) {  // build 87
				std::string which;
				for (int i = 0; i < 64; ++i) {
					if (s.rayTriggerLayers & (1ull << i)) {
						which += std::format("{}{}", which.empty() ? "" : ",", i);
					}
				}
				events += std::format(" triggersPassed:{} (layer {})", s.rayTriggersPassed, which);
			}
			s.rayTriggersPassed = 0;
			s.rayTriggerLayers = 0;
			s.maxDrift = 0.0f;
			REX::INFO("{}: {:5.1f} km/h, wheels {}/{} (near {}), substeps {}, frame {:.1f} ms, in T{:.0f} B{:.0f} S{:+.0f}, pos ({:.1f}, {:.1f}, {:.1f}) m, "
					  "yaw {:+.0f} deg/s (max {:.0f}), roll {:+.0f} (lean target {:+.0f}) pitch {:+.0f} (max tilt off target {:.0f}, max tilt rate {:.0f} deg/s), wheel rays {} missed {}, rays{} total-miss:{}{}{}",
				s.riding ? "ride" : "idle", s.vehicle.SpeedMS() * 3.6f, s.vehicle.WheelsInContact(), s.vehicle.NumWheels(), s.vehicle.WheelsNearGround(), a_steps, a_frameDt * 1000.0f,
				a_input.throttle, a_input.brake, a_input.steer, st.pos.x, st.pos.y, st.pos.z,
				s.vehicle.YawRateDeg(), vs.maxYawRateDeg, s.vehicle.RollDeg(), s.vehicle.LeanDeg(), s.vehicle.PitchDeg(), vs.maxTiltDeg, vs.maxRollRateDeg,
				vs.wheelRays, vs.wheelMisses, layers, s.rayMisses, events,
				s.waitingFor3D ? ", waiting for 3D" : "");
			s.rayMisses = 0;
		}

		// on-screen readout (HUD notification every 2 s; notifications queue, so not faster)
		void ShowHud(double a_now)
		{
			auto& s = S();
			if (!s.hudOn || a_now - s.lastHudTime < 2.0) {
				return;
			}
			s.lastHudTime = a_now;
			if (!CrateRef()) {
				RE::SendHUDMessage::ShowHUDMessage("Moto: no crate", nullptr, false, false);
				return;
			}
			const auto& vs = s.vehicle.Stats();
			const auto  msg = std::format("Moto {:.0f} km/h | wheels {}/{} | lean {:.0f} | yaw {:.0f}/s | floor {} wall {} sweep {} lift {}",
				 s.vehicle.SpeedMS() * 3.6f, s.vehicle.WheelsInContact(), s.vehicle.NumWheels(), s.vehicle.LeanDeg(), vs.maxYawRateDeg,
				 s.hudFloor, s.hudWall, s.hudSweep, s.hudLift);
			RE::SendHUDMessage::ShowHUDMessage(msg.c_str(), nullptr, false, false);
		}

		// Build 145 (WaterLost.h): the bike lies too deep in water to get on: it's lost, its engine broken (with damage on), and back by the cave near Red Rocket after
		// 3 hours of the game's time (WaterLost::kHours). Broken now and not when it's back, so what she repairs in the water, where she can still reach it, stays repaired.
		void WatchLost()
		{
			auto&      s = S();
			const auto ref = CrateRef();
			if (!ref) {
				return;
			}
			const Vec3    spot{ WaterLost::kAt[0], WaterLost::kAt[1], WaterLost::kAt[2] };
			const auto    cell = ref->GetParentCell();
			const float   days = DaysPassed();
			std::uint32_t herWorld = 0, herInterior = 0;
			PlayerSpace(herWorld, herInterior);
			WaterLost::Seen seen{ .days = days,
				.riding = s.riding,
				.busy = s.repair.on || s.modifyOpen || s.kneel.phase != Kneel::kNone || s.mountWait.on || Inserting(),
				.drawn = ref->Get3D() && !s.waitingFor3D && cell && cell->IsAttached(),
				.atRest = !s.awake,
				.tooDeep = Cfg().waterDeepM - 0.05f,
				.nearSpot = herWorld == WaterLost::kWorld && (ToMetres(Player()->data.location) - spot).Length() < WaterLost::kKeepOff };
			if (seen.drawn) {
				seen.depth = BikeDepth();
			}
			const auto next = s.lost.Step(seen);
			if (next == WaterLost::Next::kLost) {
				const float was = 100.0f - BikeWear::Of(BikeLook::kEngine);
				const bool  harm = Holotape::Damage();
				if (harm) {
					BikeWear::Take(BikeLook::kEngine, 100.0f);
				}
				const auto& at = s.vehicle.State().pos;
				REX::INFO("water: the bike is lost, {:.2f} m deep at ({:.1f}, {:.1f}, {:.1f}) m; engine {:.1f} -> {:.1f} %{}; back by the cave at {:.3f} days, now {:.3f}",
					seen.depth, at.x, at.y, at.z, was, 100.0f - BikeWear::Of(BikeLook::kEngine), harm ? "" : " (damage is off)", s.lost.due, days);
				RE::SendHUDMessage::ShowHUDMessage(std::format("The motorcycle is lost in the water. It will be back by the cave near Red Rocket in {} hours", WaterLost::kHours).c_str(), nullptr, false, false);
			} else if (next == WaterLost::Next::kBack) {
				const auto world = RE::TESForm::GetFormByID<RE::TESWorldSpace>(WaterLost::kWorld);
				if (!IsPersistentRef(ref)) {
					KeepBike(ref, "lost, before it goes to the cave");
				}
				if (!world || !IsPersistentRef(ref)) {  // one that isn't persistent would be unloaded by the move
					s.lost.due = days + 1.0f / 24.0f;
					REX::ERROR("water: the lost bike can't be moved to the cave ({}); tried again in an hour of the game's time", world ? "the game doesn't keep it in memory" : "no Commonwealth");
					return;
				}
				REX::INFO("water: the lost bike's time is up (due at {:.3f} days, now {:.3f}): to the cave near Red Rocket", s.lost.due, days);
				MoveBikeTo(spot, Quat{ WaterLost::kTurn[0], WaterLost::kTurn[1], WaterLost::kTurn[2], WaterLost::kTurn[3] }.Normalized(), nullptr, world, "lost in the water");
			}
		}

		// build 122: the quest "Out on Bail", only in saves without the bike
		void TickQuest()
		{
			const auto& s = S();
			const auto  ref = CrateRef();
			Quest::Tick({ .there = ref || s.savedBikeID || s.awaitingSavedBike || s.saved.valid,
				.drawn = ref && !s.waitingFor3D && ref->Get3D(),
				.fueled = ref && s.core.present && !Inserting(),
				.inPlace = s.repair.done });
		}

		// build 139: how deep the bike is after this frame's steps; the log gets a line when it's out of the water again
		void WatchWater(double a_now)
		{
			auto&       s = S();
			auto&       w = s.water;
			const float kmh = s.vehicle.SpeedMS() * 3.6f;
			w.depth = std::max(s.vehicle.DepthUnder(w.surface), -1000.0f);
			if (w.depth > 0.05f) {
				if (w.since < 0.0) {
					w.since = a_now;
					w.deepest = 0.0f;
					w.kmhIn = w.kmhLeast = kmh;
				}
				w.deepest = std::max(w.deepest, w.depth);
				w.kmhLeast = std::min(w.kmhLeast, kmh);
			} else if (w.since >= 0.0 && w.depth < 0.0f) {
				REX::INFO("water: through it in {:.1f} s, up to {:.2f} m deep; in at {:.0f} km/h, slowest {:.0f}, out at {:.0f}; {} small splashes, {} of spray (the biggest x{:.2f})",
					a_now - w.since, w.deepest, w.kmhIn, w.kmhLeast, kmh, w.wades, w.sprays, w.biggest);
				w.since = -1.0;
				w.wades = w.sprays = 0;
				w.biggest = 0.0f;
			}
		}

		void UpdatePassenger(RE::TESObjectREFR* a_bike, double a_now);
		float g_gameDelta = 0.0f;  // the game's own frame time, passed to Actor::Update

		void Frame()
		{
			auto&        s = S();
			const double now = Platform::NowSeconds();
			const float  wallDt = static_cast<float>(std::min(now - s.lastFrameTime, 0.25));
			s.lastFrameTime = now;
			// Clock: the game's frame time. Our hook runs at uneven points within the frame (the phase 3 test 3
			// capture showed it alternating 6 ms / 12 ms while frames are shown evenly), so timing the physics
			// by the wall clock moved the bike 3.6 cm, then 8 cm, then 3.6 cm per shown frame: judder.
			// the same frame time the camera and the rest of the game use this frame (0 while the game is paused)
			const auto  timer = RE::BSTimer::GetSingleton();
			const bool  haveTimer = timer && timer->delta >= 0.0f && timer->delta < 0.25f;
			const float gameDelta = haveTimer ? timer->delta : g_gameDelta;
			const bool  useGame = Cfg().clockSource == 0 && (haveTimer || (gameDelta > 0.0f && gameDelta < 0.25f));
			const float frameDt = useGame ? gameDelta : wallDt;

			++s.hookCalls;
			if (now - s.hookWindowStart >= 1.0) {
				s.hookCallsLastSecond = s.hookCalls;
				s.hookCalls = 0;
				s.hookWindowStart = now;
			}

			const auto& cfg = Cfg();
			const bool  keysAllowed = Platform::GameHasFocus() && !MenuBlocksKeys();

			// build 18: the bike the loaded save names is picked up before anything else could make a new one
			// (build 19: if it isn't in memory yet, it's waited for in the twice-a-second check below)
			if (s.savedBikeID && !s.awaitingSavedBike && !CrateRef()) {
				if (AdoptSavedBike(false) == Pickup::kNotInMemory) {
					s.awaitingSavedBike = true;
					s.awaitNearSince = 0.0;
				}
			}

			const bool testKeys = keysAllowed && cfg.testTools;  // build 159
			if (s.reloadKey.Pressed(cfg.keyReload, testKeys)) {
				auto& c = GetSettings();
				c.Load();
				REX::INFO("settings reloaded");
				c.LogValues();
				ConfigureRecorder();
				s.vehicle.Configure(c);
				if (c.rayLayer >= 0) {
					s.rayLayer = c.rayLayer;
				}
				s.calibrated = false;
				s.activeMethod = -1;
				RE::SendHUDMessage::ShowHUDMessage("Motorcycle settings reloaded", nullptr, false, false);
			}

			UpdateMountMove(frameDt);  // build 179
			WatchListeners(now);       // build 212, only the log
			UpdateCompanions(now);     // build 238
			// Activate on the bike (from the event sink): get on
			if (s.mountRequested.exchange(false) && !s.riding && cfg.activateToRide && !s.waitingFor3D && CrateRef() &&
				now - s.lastDismount > 0.75) {
				REX::INFO("activated the bike: getting on");
				Mount();
			}
			UpdateMountWait();  // build 89
			// hold Activate (the game's key for it, build 152, or its button on the controller, build 191) while riding: get off, like leaving power armor; or click it (build 180, the tape's
			// "Getting Off", GetOffButton.h). Up to build 151
			// a tap put a core in if the bike had none; nothing can be picked up while riding, so there never was one to put in (Arli)
			if (s.riding && cfg.activateToRide && !GettingOnOrOff()) {
				const bool press = Holotape::GetsOffOnPress();
				const bool down = GameKeys::Down(GameKeys::kActivate) || GameKeys::PadDown(GameKeys::Pad(), GameKeys::kActivate);
				const bool held = down && s.getOff.since >= 0.0;
				if (s.getOff.Look(down, keysAllowed, press, cfg.dismountHoldSec, now)) {
					Tips::teller.Known(Tips::kGetOff);  // build 154: she knows
					const char* how = held ? "held Activate" : "pressed Activate";
					if (!StartGetOff(how)) {  // build 181
						Dismount(how);
					}
				}
			}
			SwitchHeadlight(keysAllowed, now);
			if (Holotape::TakeRecovery()) {
				RecoverBike();
			}
			if (s.recordKey.Pressed(cfg.keySaveRecording, testKeys) && cfg.recEnabled) {
				const int n = Recorder::SaveLast(now);
				REX::INFO("ride recorder: key pressed, saving the last {} s ({} frames)", cfg.recKeySec, n);
				RE::SendHUDMessage::ShowHUDMessage(n ? "Moto recorder: last seconds saved" : "Moto recorder: nothing recorded (not riding)", nullptr, false, false);
			}
			Recorder::Tick(now);
			if (s.hudKey.Pressed(cfg.keyDebugHud, testKeys)) {
				s.hudOn = !s.hudOn;
				s.hudFloor = s.hudSweep = s.hudLift = s.hudWall = 0;
				s.lastHudTime = 0.0;
				REX::INFO("debug readout {}", s.hudOn ? "on" : "off");
				if (!s.hudOn) {
					RE::SendHUDMessage::ShowHUDMessage("Moto readout off", nullptr, false, false);
				}
			}
			ShowHud(now);

			// respawn a saved crate once the player is in its world (checked twice a second)
			if (now - s.lastPendingCheck >= 0.5) {
				s.lastPendingCheck = now;
				Holotape::Tell(DaysPassed(), IsIndoors());  // build 133
				if (!CrateRef()) {
					if (s.riding) {
						REX::WARN("crate reference is gone while riding (cell unloaded?)");
						s.riding = false;
						PutControllerWhereSheIs("the bike is gone");  // build 84
						ForgetFeetFromTheSeat("the bike is gone");    // build 183
						BlockPlayerInput(false);
						RestoreCamera();
					}
					s.crate.reset();
					if (s.awaitingSavedBike) {
						AwaitSavedBike(now);  // build 19: never a second bike while the saved one may still come
					} else {
						TryRespawnSaved("restored from save");
					}
				} else if ((s.riding || s.awake) && now >= s.nextMoveTry) {
					// The ref stays in the cell it was created in, and its 3D hangs under that cell's
					// node, so it is hidden or unloaded with that cell. When the bike crosses a border it is
					// moved into the cell at its position (build 17; up to 16 it was replaced by a new ref).
					// Build 117: checked by the cell the bike is in now (CellProblem passes a bike with no cell or
					// indoors). Up to build 116 a switch set when the bike was made, called over or picked up from
					// the save decided it; picked up with no cell yet (its area not loaded at the load) it stayed off,
					// the bike was left in its first cell, and the 3D watchdog swapped it once that cell let go
					// (TEST.md build 114 Test 2).
					const auto  ref = CrateRef();
					const auto& st = s.vehicle.State();
					std::string detail;
					if (const char* why = CellProblem(ref, st.pos, detail)) {
						MoveBikeToItsCell(ref, why, detail, now);
					}
				}
				RemoveLeftovers();  // build 22: after the above, so the bike in use is known
				TickQuest();
				WatchLost();  // build 145
			} else if (s.repair.done) {
				TickQuest();  // build 129: the old motorcycle goes as soon as the rideable one is seen in its place
			}

			UpdateTips(now);
			UpdateDamageIcon(now);
			UpdateCoreMeter(now);  // before the next check: also takes it away when a loaded save has no bike

			if (!s.riding) {
				PassengerOff("the ride is over", Off::kThere);  // build 158: only if it ended otherwise than by getting off (the bike is gone)
			}

			const auto ref = CrateRef();
			Gunfire::Watch(ref ? s.crate : RE::ObjectRefHandle(), s.riding);
			if (!ref) {
				UpdateHeadlight(nullptr);  // no bike, no light
				return;
			}
			UpdateHits(ref);
			UpdateInjector(frameDt);
			UpdateTicking(ref, frameDt, now);  // build 232
			EndRideIfTaken(ref, "in the frame");  // build 81c: before anything puts her on the seat again
			// build 82, Arli: a conversation started at her while riding (someone walks up and talks to her, a quest's scene): "we'll
			// have it pull her off the bike". She gets off as with the button. Up to build 81 the ride went on, the bike's keys still read
			if (s.riding && ConversationOpen()) {
				Dismount("a conversation started");
			}
			// Build 139 (PROGRESS.md section 6, 6b): deeper than the seat the engine dies and she's off the bike, which sinks. Off as with the
			// button; FindDismountSpot puts her into the water beside it, swimming or standing as the game has people in water that deep.
			if (s.riding && s.water.depth > cfg.waterDeepM) {
				REX::INFO("water: {:.2f} m deep at {:.0f} km/h, over {} m: the engine dies and she's off", s.water.depth, s.vehicle.SpeedMS() * 3.6f, cfg.waterDeepM);
				Dismount("the water is too deep");
				s.water.lookAt = now + 1.0;
				TellTooDeep();
			}
			if (s.water.lookAt >= 0.0 && now >= s.water.lookAt) {
				s.water.lookAt = -1.0;
				const Vec3  feet = ToMetres(Player()->data.location);
				const float over = WaterAt(feet) - feet.z;
				REX::INFO("water: a second after that she's {}, the water {:.2f} m over her feet ({:.0f} % of her height, {:.2f} m; swimming starts at {:.0f} %)",
					Player()->IsSwimming() ? "swimming" : "standing", over, 100.0f * over / HerHeight(), HerHeight(), 100.0f * SwimsFrom());
			}

			// keep a parked crate asleep; wake it while riding
			if (!s.riding && s.awake) {
				const float dist = (s.vehicle.State().pos - ToMetres(Player()->data.location)).Length();
				s.restTime = s.vehicle.IsResting() ? s.restTime + frameDt : 0.0f;
				if (s.restTime > 1.0f || dist > 250.0f) {
					s.awake = false;
					RememberPlacement();
					REX::INFO("crate parked (asleep){}", dist > 250.0f ? " - player far away" : "");
				}
			}

			Moto::DriveInput input;
			int              steps = 0;
			if (s.awake && ref->Get3D()) {
				if (s.riding) {
					input = ReadDriveInput(keysAllowed && !GettingOnOrOff());
					input.loose = s.dust.soft;
					UpdateCore(frameDt, now, input);
					const int bits = (input.throttle > 0.5f ? 1 : 0) | (input.brake > 0.5f ? 2 : 0) | (input.steer > 0.5f ? 4 : 0) | (input.steer < -0.5f ? 8 : 0) | (input.rearBrake ? 16 : 0);
					SteerByView(input);  // build 247; after the line for the log, which is about what is pressed
					if (bits != s.lastInputBits) {
						s.lastInputBits = bits;
						REX::INFO("input: throttle {} brake {} left {} right {}{}", bits & 1 ? 1 : 0, bits & 2 ? 1 : 0, bits & 4 ? 1 : 0, bits & 8 ? 1 : 0, bits & 16 ? " hand brake" : "");
					}
				} else {
					input.handbrake = true;
				}

				const auto  bumps = s.vehicle.Stats().bumps;
				const float speedBefore = s.vehicle.SpeedMS();
				s.solid.nearest = 1e9f;
				auto parts = BikeWear::Work();
				parts.drive *= kRideBoost;
				parts.topSpeed *= kRideBoost;
				s.vehicle.SetParts(parts);
				input.water = s.water.surface = WaterAt(WheelsBottom(), ref->GetParentCell());  // build 139
				LookForBodies(now);  // build 157: the big ones stop it like a wall ...
				steps = s.vehicle.Advance(frameDt, input, MakeRayFn(), [](const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max) {
					const int n = NearSolids(a_centre, a_radius, a_points, a_max);
					return n + NearBodies(a_centre, a_radius, a_points + n, a_max - n);
				});
				WatchWater(now);
				if (s.riding) {  // build 177
					s.track.Note(s.vehicle.State().pos, s.vehicle.State().rot, s.vehicle.WheelsInContact() == s.vehicle.NumWheels() && s.water.depth <= 0.0f);
				}
				if (s.vehicle.Stats().bumps > bumps && now - s.solid.lastBump > 0.5 && s.solid.bumpsLogged < 300) {
					++s.solid.bumpsLogged;
					const auto& st = s.vehicle.State();
					REX::INFO("ran into something solid: layer {}, ref {:08X} base {:08X}, {:.2f} m above the ground line at ({:.1f}, {:.1f}, {:.1f}) m, {:.0f} -> {:.0f} km/h",
						s.solid.layer, s.solid.ref, s.solid.base, s.solid.at.z - (st.pos.z - s.vehicle.RideHeight()), s.solid.at.x, s.solid.at.y, s.solid.at.z, speedBefore * 3.6f, s.vehicle.SpeedMS() * 3.6f);
				}
				if (s.vehicle.Stats().bumps > bumps) {
					s.solid.lastBump = now;
				}
				NoteHandBrake(now, input);
				// build 121: each time the tail steps out (the spinning rear tyre), one line when it is back in line
				if (const float tail = s.vehicle.HandBrakeOn() ? 0.0f : s.vehicle.TailOutDeg(); std::fabs(tail) > 1.0f) {
					if (s.tailMost == 0.0f) {
						s.tailSince = now;
					}
					if (std::fabs(tail) > std::fabs(s.tailMost)) {
						s.tailMost = tail;
						s.tailKmh = s.vehicle.SpeedMS() * 3.6f;
						s.tailSpin = s.vehicle.WheelSpin();
						s.tailDirt = input.loose;
					}
				} else if (s.tailMost != 0.0f && std::fabs(tail) < 0.5f) {
					REX::INFO("tail out: up to {:.1f} deg (the nose to the {}) at {:.0f} km/h on {}, the rear tyre spinning {:.1f} m/s; in line again after {:.2f} s",
						std::fabs(s.tailMost), s.tailMost > 0.0f ? "left" : "right", s.tailKmh, s.tailDirt ? "loose ground" : "hard ground", s.tailSpin, now - s.tailSince);
					s.tailMost = 0.0f;
				}

				const char* problem = s.vehicle.StateProblem();
				if (!problem) {
					problem = FallingWithNothingBelow();  // build 101
				}
				if (problem) {
					ResetCrateInFront(problem);
				} else {
					UpdateWear(frameDt);
					HitBodies(now);  // ... and the small ones are knocked aside
					UpdateWaterEngine(frameDt, now);
				}
			}

			UpdateStand(frameDt, now, input, steps);  // build 160
			s.lastFrameDt = frameDt;
			AnimateParts(ref, s.vehicle.RenderPosition(), s.vehicle.RenderRotation());
			UpdateLook();
			const bool bikePlaced = ApplyTransform(ref, s.vehicle.RenderPosition(), s.vehicle.RenderRotation()) && (PropagateParts(), true);
			{
				// frame order diagnosis: F = bike placed here, digits = pose points (0 after-anim, 3 here; 2 post-anim up to build 100)
				auto& pz = s.pose;
				pz.seq[pz.seqN] = 0;
				std::memcpy(pz.lastSeq, pz.seq, sizeof(pz.seq));
				pz.seqN = 0;
				pz.seq[pz.seqN++] = 'F';
			}
			if (bikePlaced) {
				NoteStandSpot(ref);  // build 160
				UpdateDust(ref, frameDt, now);
				UpdateSmoke(ref, frameDt);
				UpdateSplashes(ref, frameDt);
				UpdateCoreNode(ref);
				UpdateBodyMotion(ref);
			}
			UpdateHeadlight(ref);
			if (bikePlaced) {
				if (s.waitingFor3D) {
					s.waitingFor3D = false;
					REX::INFO("crate 3D loaded ({:.0f} ms)", (Platform::NowSeconds() - s.waitStart) * 1000.0);
					DeleteOldCrate("replacement has 3D");
				}
			}


			// watchdog: while riding, a crate without visible 3D for over a second is respawned where it is
			if (s.riding) {
				const auto root = ref->Get3D();
				const auto cellNow = ref->GetParentCell();
				const bool missing = !root || root->GetAppCulled() || (cellNow && !cellNow->IsInterior() && !cellNow->IsAttached());
				if (!missing) {
					s.no3DSince = 0.0;
				} else if (s.no3DSince == 0.0) {
					s.no3DSince = now;
				} else if (now - s.no3DSince > 1.0) {
					REX::WARN("crate had no visible 3D for {:.1f} s ({}); respawning it where it is", now - s.no3DSince,
						!root ? "no 3D" : root->GetAppCulled() ? "culled" : "cell not attached");
					const auto& st = s.vehicle.State();
					const Vec3  pos = st.pos;
					const Quat  rot = st.rot;
					DeleteCrateRef("no visible 3D");
					if (CreateCrateRef(pos, rot, "3D watchdog", true)) {
						++s.respawns;
					}
					return;  // the old ref pointer is stale; carry on next frame
				}
			}

			if (s.riding) {
				if (!Cfg().bikeCollisionWhileRiding && ref->Get3D() && (s.noCollisionRef != ref->GetFormID() || BikeBodyId(ref) != s.noCollisionBody)) {
					SetBikeCollision(ref, false);
				}
				if (Cfg().inputMode == 0 && s.inputBlocked && RideHandlersUsable()) {
					SetRideHandlers(false);  // the game may switch them back on (menus, its own enable events)
				}
				if (s.insert.ownEyes) {
					PlaceInsertView(ref);
				} else {
					AttachPlayer(frameDt);
				}
			}

			s.lastThrottle = input.throttle;
			s.lastSteer = input.steer;
			s.lastBrake = input.brake;
			s.lastHandBrake = s.riding && input.rearBrake && Cfg().handBrakeEnabled;
			UpdatePose(frameDt, now);
			if (bikePlaced && s.riding) {
				// Build 21: pose her where the bike is now. The game's player update runs her animation (pose points 0 and
				// 2) before this frame step moves the bike. After this it refreshes her 3D once more (FUN_140D62410), but
				// with a flag (0x800) that leaves every bone with a ragdoll body where it was (FUN_1416C8AC0), and her COM
				// has one, so without this pass her whole body is drawn one frame of travel behind the bike.
				ApplyRiderPose(3);
				UpdatePassenger(ref, now);  // build 158: after her, as they hold on to her
			}
			UpdateFlame(ref, frameDt, now);
			UpdateSound(frameDt);
			UpdateRumble(frameDt, steps);
			UpdateNoise(frameDt);
			KeepRideView();
			LogCamera(now);

			if (s.awake && now - s.lastLogTime >= 1.0) {
				s.lastLogTime = now;
				RememberPlacement();
				LogSecond(frameDt, steps, input);
				const auto& vs = s.vehicle.Stats();
				s.hudFloor += vs.floorPushes;
				s.hudSweep += vs.sweepCatches;
				s.hudLift += vs.lifts;
				s.hudWall += vs.walls + vs.bumps;
				s.vehicle.ResetStats();
			}
		}

		// ------------------------------------------------------------------ co-save

		void OnSave(const F4SE::SerializationInterface* a_intfc)
		{
			const auto& s = S();
			{
				struct
				{
					std::uint32_t present;
					float         charge;
				} core{ s.core.present ? 1u : 0u, s.core.charge };
				if (a_intfc->WriteRecord(kRecordCore, kRecordCoreVersion, &core, sizeof(core))) {
					REX::INFO("co-save: fusion core written ({}, {:.1f} %)", core.present ? "in" : "none", core.charge);
				}
			}
			{
				// build 47: one finish and one shine number per part; what is only being looked at in the Modify screen isn't saved
				const auto look = BikeLook::fitted.load();
				static_assert(sizeof(look) == BikeLook::kParts * 2);
				if (a_intfc->WriteRecord(kRecordLook, kRecordLookVersion, look.data(), sizeof(look))) {
					REX::INFO("co-save: look written ({})", BikeMesh::Name(look));
				} else {
					REX::ERROR("co-save: failed to write the look");
				}
				const std::uint32_t built = PartsSave::OldBuilt();
				if (a_intfc->WriteRecord(kRecordBuilt, kRecordBuiltVersion, &built, sizeof(built))) {
					REX::INFO("co-save: parts built written ({:02X})", built);
				} else {
					REX::ERROR("co-save: failed to write the parts built");
				}
				const auto lost = PartsSave::OldWear();
				static_assert(sizeof(lost) == BikeLook::kParts * 2 * sizeof(float));
				if (a_intfc->WriteRecord(kRecordWear, kRecordWearVersion, &lost, sizeof(lost))) {
					REX::INFO("co-save: condition written ({})", BikeWear::Conditions());
				} else {
					REX::ERROR("co-save: failed to write the condition");
				}
				const auto parts = PartsSave::ToSave();  // build 222
				if (a_intfc->WriteRecord(kRecordParts, kRecordPartsVersion, &parts, sizeof(parts))) {
					REX::INFO("co-save: models written ({})", BikeMesh::Strengths());
				} else {
					REX::ERROR("co-save: failed to write the models");
				}
			}
			{
				const SavedLamp lamp{ Headlight::built, static_cast<std::uint8_t>(Headlight::fitted.load()), static_cast<std::uint8_t>(Headlight::on ? 1 : 0), 0 };
				if (a_intfc->WriteRecord(kRecordLamp, kRecordLampVersion, &lamp, sizeof(lamp))) {
					REX::INFO("co-save: headlight written ({} fitted, built {:03X}, switched {})", Headlight::kKinds[lamp.fitted].name, lamp.built, lamp.on ? "on" : "off");
				} else {
					REX::ERROR("co-save: failed to write the headlight");
				}
			}
			{
				const auto distance = Distance::ToSave();
				if (a_intfc->WriteRecord(kRecordDistance, kRecordDistanceVersion, &distance, sizeof(distance))) {
					REX::INFO("co-save: distance written ({:.2f} miles, perks {:X})", Distance::Miles(), distance.had);
				} else {
					REX::ERROR("co-save: failed to write the distance");
				}
				const std::uint32_t fenders = Fenders::fitted;
				if (a_intfc->WriteRecord(kRecordFenders, kRecordFendersVersion, &fenders, sizeof(fenders))) {
					REX::INFO("co-save: fenders written ({})", Fenders::kNames[fenders]);
				} else {
					REX::ERROR("co-save: failed to write the fenders");
				}
				if (const auto emptied = Salvage::emptied.ToSave(DaysPassed()); !emptied.empty()) {
					if (a_intfc->WriteRecord(kRecordSalvage, kRecordSalvageVersion, emptied.data(), static_cast<std::uint32_t>(emptied.size() * sizeof(Salvage::Entry)))) {
						REX::INFO("co-save: salvaged motorcycles written ({})", emptied.size());
					} else {
						REX::ERROR("co-save: failed to write the salvaged motorcycles");
					}
				}
				const auto bags = Bags::ToSave();
				if (a_intfc->WriteRecord(kRecordBags, kRecordBagsVersion, &bags, sizeof(bags))) {
					REX::INFO("co-save: saddlebags written ({} fitted, built {:X})", Bags::kPairs[bags.fitted].name, bags.built);
				} else {
					REX::ERROR("co-save: failed to write the saddlebags");
				}
			}
			{
				const auto flame = Flame::ToSave();
				if (a_intfc->WriteRecord(kRecordFlame, kRecordFlameVersion, &flame, sizeof(flame))) {
					REX::INFO("co-save: flame color written ({} fitted, built {:X})", Flame::kKinds[flame.fitted].name, flame.built);
				} else {
					REX::ERROR("co-save: failed to write the flame's color");
				}
			}
			{
				const auto tape = Holotape::Saved();
				if (a_intfc->WriteRecord(kRecordTape, kRecordTapeVersion, &tape, sizeof(tape))) {
					REX::INFO("co-save: holotape written ({:X}: {})", tape, Holotape::Described());
				} else {
					REX::ERROR("co-save: failed to write the holotape's settings");
				}
				if (const float at = Holotape::SavedRecovery(); at >= 0.0f) {
					if (a_intfc->WriteRecord(kRecordRecovery, kRecordRecoveryVersion, &at, sizeof(at))) {
						REX::INFO("co-save: last recovery written (at {:.3f} days, now {:.3f})", at, DaysPassed());
					} else {
						REX::ERROR("co-save: failed to write the last recovery");
					}
				}
				if (s.lost.Lost()) {
					if (a_intfc->WriteRecord(kRecordLost, kRecordLostVersion, &s.lost.due, sizeof(s.lost.due))) {
						REX::INFO("co-save: the bike is lost in the water, written (back at {:.3f} days, now {:.3f})", s.lost.due, DaysPassed());
					} else {
						REX::ERROR("co-save: failed to write that the bike is lost");
					}
				}
				if (const std::uint32_t had = Tips::teller.had; had) {
					if (a_intfc->WriteRecord(kRecordTips, kRecordTipsVersion, &had, sizeof(had))) {
						REX::INFO("co-save: tips she has had written ({:X})", had);
					} else {
						REX::ERROR("co-save: failed to write the tips she has had");
					}
				}
			}
			// build 19: while the bike of an older save is still awaited, the co-save names it again (without a BIKE
			// record the next load would take the save for a pre-18 one and make a second bike)
			const auto          bikeRef = CrateRef();
			const std::uint32_t id = bikeRef ? bikeRef->GetFormID() : s.awaitingSavedBike ? s.savedBikeID : 0;
			if (id) {
				if (a_intfc->WriteRecord(kRecordBike, kRecordBikeVersion, &id, sizeof(id))) {
					REX::INFO("co-save: bike reference {:08X} written ({})", id,
						bikeRef ? "the game saves the bike itself" : "still waiting for it to load");
				} else {
					REX::ERROR("co-save: failed to write the bike record");
				}
			}
			if (!s.saved.valid) {
				return;
			}
			CrateRecord rec{};
			rec.worldFormID = s.saved.worldFormID;
			rec.interiorFormID = s.saved.interiorFormID;
			rec.pos[0] = s.saved.pos.x;
			rec.pos[1] = s.saved.pos.y;
			rec.pos[2] = s.saved.pos.z;
			rec.rot[0] = s.saved.rot.w;
			rec.rot[1] = s.saved.rot.x;
			rec.rot[2] = s.saved.rot.y;
			rec.rot[3] = s.saved.rot.z;
			if (a_intfc->WriteRecord(kRecordCrate, kRecordVersion, &rec, sizeof(rec))) {
				REX::INFO("co-save: crate written (world {:08X} interior {:08X} at {:.1f}, {:.1f}, {:.1f} m)",
					rec.worldFormID, rec.interiorFormID, rec.pos[0], rec.pos[1], rec.pos[2]);
			} else {
				REX::ERROR("co-save: failed to write crate record");
			}
		}

		void OnLoad(const F4SE::SerializationInterface* a_intfc)
		{
			auto&         s = S();
			std::uint32_t type = 0, version = 0, length = 0;
			std::uint32_t      builtBefore = 0;       // build 222: what the records of builds up to 221 say, for a save without the models' record
			PartsSave::OldLost lostBefore{};
			bool               models = false;
			while (a_intfc->GetNextRecordInfo(type, version, length)) {
				if (type == kRecordCrate && version == kRecordVersion && length == sizeof(CrateRecord)) {
					CrateRecord rec{};
					if (a_intfc->ReadRecordData(&rec, sizeof(rec)) == sizeof(rec)) {
						s.saved.valid = true;
						s.saved.worldFormID = rec.worldFormID;  // base-game forms; load order independent
						s.saved.interiorFormID = rec.interiorFormID;
						s.saved.pos = { rec.pos[0], rec.pos[1], rec.pos[2] };
						s.saved.rot = Quat{ rec.rot[0], rec.rot[1], rec.rot[2], rec.rot[3] }.Normalized();
						REX::INFO("co-save: crate read (world {:08X} interior {:08X} at {:.1f}, {:.1f}, {:.1f} m)",
							rec.worldFormID, rec.interiorFormID, rec.pos[0], rec.pos[1], rec.pos[2]);
					}
				} else if (type == kRecordCore && version == kRecordCoreVersion && length == 8) {
					struct
					{
						std::uint32_t present;
						float         charge;
					} core{};
					if (a_intfc->ReadRecordData(&core, sizeof(core)) == sizeof(core)) {
						s.core.present = core.present != 0 && core.charge > 0.0f;
						s.core.charge = s.core.present ? std::clamp(core.charge, 0.0f, 100.0f) : 0.0f;
						REX::INFO("co-save: fusion core read ({}, {:.1f} %)", s.core.present ? "in" : "none", s.core.charge);
					}
				} else if (type == kRecordBike && version == kRecordBikeVersion && length == sizeof(std::uint32_t)) {
					std::uint32_t id = 0;
					if (a_intfc->ReadRecordData(&id, sizeof(id)) == sizeof(id)) {
						const auto resolved = a_intfc->ResolveFormID(id);  // created references (FF) come back unchanged
						s.savedBikeID = resolved.value_or(0);
						REX::INFO("co-save: bike reference {:08X} read{}", id, resolved ? "" : " (could not be resolved)");
					}
				} else if (type == kRecordLook && version == kRecordLookVersion && length == sizeof(BikeLook::Look)) {
					BikeLook::Look look{};
					if (a_intfc->ReadRecordData(look.data(), sizeof(look)) == sizeof(look)) {
						for (std::size_t i = 0; i < look.size(); ++i) {
							if (look[i].finish >= BikeLook::FinishesOf(i).size() || look[i].shine > 1) {
								REX::WARN("co-save: part {} has finish {}/{}, which this build doesn't know; the original instead", i, look[i].finish, look[i].shine);
								look[i] = {};
							}
							if (const auto instead = BikeLook::Instead(i, look[i].finish); instead != look[i].finish) {  // build 135
								REX::INFO("co-save: part {} has {}, which is taken out; {} instead", i, BikeLook::FinishesOf(i)[look[i].finish].name, BikeLook::FinishesOf(i)[instead].name);
								look[i].finish = instead;
							}
						}
						BikeLook::fitted = look;
						BikeLook::shown = look;
						if (look[BikeLook::kTrim].finish != 0) {
							BikeLook::built |= 1u << BikeLook::kTrim;  // on the bike, so it's hers (a save from build 47, where all was free); the other parts: PartsSave::FromOld
						}
						REX::INFO("co-save: look read ({})", BikeMesh::Name(look));
					}
				} else if (type == kRecordBuilt && version == kRecordBuiltVersion && length == sizeof(std::uint32_t)) {
					std::uint32_t built = 0;
					if (a_intfc->ReadRecordData(&built, sizeof(built)) == sizeof(built)) {
						builtBefore = built;
						BikeLook::built |= built & (1u << BikeLook::kTrim);
						REX::INFO("co-save: parts built read ({:02X})", built);
					}
				} else if (type == kRecordWear && version == kRecordWearVersion && length <= sizeof(PartsSave::OldLost) && length % (2 * sizeof(float)) == 0) {
					PartsSave::OldLost lost{};  // shorter if there are more parts by now: those are whole
					if (a_intfc->ReadRecordData(&lost, length) == length) {
						lostBefore = lost;
					}
				} else if (type == kRecordParts && version == kRecordPartsVersion && length <= sizeof(PartsSave::Parts) && length % sizeof(PartsSave::Part) == 0) {
					PartsSave::Parts parts{};  // build 222; shorter if there are more parts by now: those are as they were found
					if (a_intfc->ReadRecordData(&parts, length) == length) {
						PartsSave::Restore(parts);
						models = true;
					}
				} else if (type == kRecordTape && version == kRecordTapeVersion && length == sizeof(std::uint32_t)) {
					std::uint32_t tape = 0;
					if (a_intfc->ReadRecordData(&tape, sizeof(tape)) == sizeof(tape)) {
						Holotape::Restore(tape);
						REX::INFO("co-save: holotape read ({:X}: {})", tape, Holotape::Described());
					}
				} else if (type == kRecordRecovery && version == kRecordRecoveryVersion && length == sizeof(float)) {
					float at = -1.0f;
					if (a_intfc->ReadRecordData(&at, sizeof(at)) == sizeof(at)) {
						Holotape::RestoreRecovery(at);
						REX::INFO("co-save: last recovery read (at {:.3f} days)", at);
					}
				} else if (type == kRecordLost && version == kRecordLostVersion && length == sizeof(float)) {
					float due = -1.0f;
					if (a_intfc->ReadRecordData(&due, sizeof(due)) == sizeof(due)) {
						s.lost.Restore(due);
						REX::INFO("co-save: the bike is lost in the water, read (back at {:.3f} days)", due);
					}
				} else if (type == kRecordTips && version == kRecordTipsVersion && length == sizeof(std::uint32_t)) {
					std::uint32_t had = 0;
					if (a_intfc->ReadRecordData(&had, sizeof(had)) == sizeof(had)) {
						Tips::teller.had = had;
						REX::INFO("co-save: tips she has had read ({:X})", had);
					}
				} else if (type == kRecordLamp && version == kRecordLampVersion && length == sizeof(SavedLamp)) {
					SavedLamp lamp{};
					if (a_intfc->ReadRecordData(&lamp, sizeof(lamp)) == sizeof(lamp)) {
						// build 78: the Warped (7) and the Spiral (8) of builds 76 and 77 are gone; built, they are dropped, fitted, the Headlamp is
						const std::uint32_t gone = lamp.built & ~((1u << Headlight::kTypes) - 1);
						if (lamp.fitted >= Headlight::kTypes) {
							REX::WARN("co-save: headlight type {}, which this build doesn't have; the Headlamp instead", lamp.fitted);
							lamp.fitted = Headlight::kHeadlamp;
						}
						Headlight::built = (lamp.built & ((1u << Headlight::kTypes) - 1)) | (1u << Headlight::kHeadlamp) | (1u << lamp.fitted);
						Headlight::fitted = lamp.fitted;
						Headlight::on = lamp.on != 0;
						REX::INFO("co-save: headlight read ({} fitted, built {:03X}{}, switched {})", Headlight::kKinds[lamp.fitted].name, Headlight::built.load(),
							gone ? std::format("; dropped {:03X}, types this build doesn't have", gone) : "", lamp.on ? "on" : "off");
					}
				} else if (type == kRecordDistance && version == kRecordDistanceVersion && length == sizeof(Distance::Saved)) {
					Distance::Saved distance{};
					if (a_intfc->ReadRecordData(&distance, sizeof(distance)) == sizeof(distance)) {
						Distance::Restore(distance);
						REX::INFO("co-save: distance read ({:.2f} miles, perks {:X})", Distance::Miles(), Distance::had.load());
					}
				} else if (type == kRecordSalvage && version == kRecordSalvageVersion && length % sizeof(Salvage::Entry) == 0 && length / sizeof(Salvage::Entry) <= Salvage::kMost) {
					std::vector<Salvage::Entry> emptied(length / sizeof(Salvage::Entry));
					if (a_intfc->ReadRecordData(emptied.data(), length) == length) {
						for (auto& e : emptied) {
							e.wreck = a_intfc->ResolveFormID(e.wreck).value_or(0);  // one of an add-on that is gone: left out
						}
						Salvage::emptied.Restore(emptied);
						REX::INFO("co-save: salvaged motorcycles read ({})", emptied.size());
					}
				} else if (type == kRecordFenders && version == kRecordFendersVersion && length == sizeof(std::uint32_t)) {
					std::uint32_t fenders = 0;
					if (a_intfc->ReadRecordData(&fenders, sizeof(fenders)) == sizeof(fenders)) {
						Fenders::Restore(fenders);
						REX::INFO("co-save: fenders read ({})", Fenders::kNames[Fenders::fitted]);
					}
				} else if (type == kRecordBags && version == kRecordBagsVersion && length == sizeof(Bags::Saved)) {
					Bags::Saved bags{};
					if (a_intfc->ReadRecordData(&bags, sizeof(bags)) == sizeof(bags)) {
						Bags::Restore(bags);
						REX::INFO("co-save: saddlebags read ({} fitted, built {:X}{})", Bags::kPairs[Bags::fitted].name, Bags::built.load(), bags.fitted < Bags::kKinds ? "" : "; the kind that was on isn't in this build");
					}
				} else if (type == kRecordFlame && version == kRecordFlameVersion && length == sizeof(Flame::Saved)) {
					Flame::Saved flame{};
					if (a_intfc->ReadRecordData(&flame, sizeof(flame)) == sizeof(flame)) {
						Flame::Restore(flame);
						REX::INFO("co-save: flame color read ({} fitted, built {:X}{})", Flame::kKinds[Flame::fitted].name, Flame::built.load(), flame.fitted < Flame::kColors ? "" : "; the color that burned isn't in this build");
					}
				} else {
					REX::WARN("co-save: skipping unknown record {:08X} v{} ({} bytes)", type, version, length);
				}
			}
			if (!models) {
				PartsSave::FromOld(BikeLook::fitted, builtBefore, lostBefore);
			}
			PartsSave::Agree();
			REX::INFO("co-save: models {} ({}); condition: {}", models ? "read" : "made from a save of a build before 222", BikeMesh::Strengths(), BikeWear::Conditions());
		}

		void OnRevert(const F4SE::SerializationInterface*)
		{
			auto& s = S();
			s.saved = {};
			s.savedBikeID = 0;
			s.awaitingSavedBike = false;
			s.awaitNearSince = 0.0;
			s.leftoverScanDue = false;
			s.leftoverCells.clear();
			// build 18: the same bike reference now comes back after a load, so nothing tied to the old 3D or to its
			// form ID may carry over (the collision switch compares form IDs; parts and body motion keep pointers)
			s.parts = {};
			s.dust = {};
			s.smoke = {};
			s.water = {};
			s.lost = {};  // build 145
			s.heat = {};  // build 232: cold
			Tips::teller = {};  // build 154: none had yet
			s.bodyMotion = {};
			s.noCollisionRef = 0;
			s.noCollisionBody = 0xFFFFFFFF;
			s.core.present = false;
			s.core.charge = 0.0f;
			s.insert = {};
			s.core.root = nullptr;
			s.core.node = nullptr;
			BikeLook::fitted = BikeLook::Look{};  // old all over, unless the save that is loading says otherwise
			BikeLook::shown = BikeLook::Look{};
			BikeLook::built = 0;
			PartsSave::Reset();  // as they were found and whole: a new game, or a save from before build 55
			BikeWear::renewed = 0;
			Gunfire::Watch({}, false);
			Gunfire::Take();
			Holotape::Restore(0);  // as it comes: a new game, or a save from before build 60
			Holotape::RestoreRecovery(-1.0f);  // none done yet
			Quest::Forget();       // build 122
			s.repair = {};         // build 129
			s.repairRequested = false;
			LampOff("a save is loading or a game starting");
			TailOff();
			s.lamp = {};
			Headlight::Reset();  // the Headlamp, switched on: a new game, or a save from before build 76
			Distance::Restore({});  // from zero: a new game, or a save from before build 225
			Salvage::emptied.Restore({});  // none: a new game, or a save from before build 249
			Fenders::Restore(Fenders::kBoth);  // a new game, or a save from before build 224
			Bags::Reset();  // none: a new game, or a save from before build 185
			Flame::Reset();  // blue: a new game, or a save from before build 192
			s.crate.reset();  // references from the previous game are gone
			s.riding = false;
			s.awake = false;
			s.waitingFor3D = false;
		}

		// ------------------------------------------------------------------ hook

		using UpdateFn = void (*)(RE::Actor*, float);
		UpdateFn g_originalUpdate{ nullptr };

		// runs the per-frame step at most once per rendered frame
		void RunFrameOnce(char a_where)
		{
			auto&      s = S();
			const auto gs = RE::BSGraphics::State::GetSingleton();
			const auto fc = gs ? gs->frameCount : 0u;
			// a second player update in the same rendered frame is skipped (unless the counter seems stuck)
			if (gs && fc == s.lastRenderFrame && Platform::NowSeconds() - s.lastFrameTime < 0.05) {
				++s.skippedDouble;
				return;
			}
			s.lastRenderFrame = fc;
			s.ranIn = a_where;
			Frame();
			s.actorCalls = 0;
		}

		// ------------------------------------------------------------------ rider pose

		template <class T>
		T Driver_PoseReset(const T& a_old)
		{
			T n{};
			n.lastLog = a_old.lastLog;
			return n;
		}

		Rider::Xf ToXf(const RE::NiTransform& a_t)
		{
			Rider::Xf  x;
			const Mat3 m = FromNi(a_t.rotate);
			x.R = Cfg().renderTranspose ? m.Transposed() : m;
			x.t = FromNi(a_t.translate);
			x.s = a_t.scale;
			return x;
		}

		RE::NiTransform FromXf(const Rider::Xf& a_x, RE::NiTransform a_keep)
		{
			a_keep.rotate = ToNi(Cfg().renderTranspose ? a_x.R.Transposed() : a_x.R);
			a_keep.translate = { a_x.t.x, a_x.t.y, a_x.t.z };
			a_keep.scale = a_x.s;
			return a_keep;
		}

		Vec3 Apply(const Rider::Xf& a_x, const Vec3& a_p) { return a_x.t + a_x.R * (a_p * a_x.s); }
		Vec3 V3(const std::array<float, 3>& a) { return { a[0], a[1], a[2] }; }

		bool SameTransform(const RE::NiTransform& a, const RE::NiTransform& b)
		{
			return std::memcmp(&a.rotate, &b.rotate, sizeof(a.rotate)) == 0 && a.translate.x == b.translate.x &&
			       a.translate.y == b.translate.y && a.translate.z == b.translate.z && a.scale == b.scale;
		}

		// Fingers and upper arm twists live in the skeleton's flattened bone tree. Such a bone is kept in its tree entry until
		// something asks the game for it by name; that makes a node for it, and from then on the node counts and the entry is
		// only a copy of it. The game's animation writer (ID 2258070), transform pass (ID 2270082) and skinning all check which
		// one it is each time they touch the bone, so this does too.
		RE::NiTransform* PoseLocal(int a_i)
		{
			const auto& pz = S().pose;
			if (const auto fb = pz.flat[a_i]) {
				return fb->node ? &fb->node->local : &fb->local;
			}
			return pz.bones[a_i] ? &pz.bones[a_i]->local : nullptr;
		}

		// build 182: whether a_bone comes to a_above going up, and what lies between
		bool FindBetween(const RE::NiAVObject* a_bone, const RE::NiAVObject* a_above, Between& a_out)
		{
			a_out = {};
			for (RE::NiAVObject* p = a_bone->parent; p; p = p->parent) {
				if (p == a_above) {
					return true;
				}
				if (a_out.count == ExtraBones::kMost) {
					break;
				}
				a_out.node[a_out.count++] = p;
			}
			a_out = {};
			return false;
		}

		// what lies between, as one step, as it is now
		Rider::Xf StepOf(const Between& a_between)
		{
			Rider::Xf step{};  // no turn, no shift, size 1
			for (int k = a_between.count - 1; k >= 0; --k) {
				step = ExtraBones::Put(step, ToXf(a_between.node[k]->local));
			}
			return step;
		}

		bool FindPoseBones(RE::NiAVObject* a_root)
		{
			auto&       pz = S().pose;
			const auto& cfg = Cfg();
			pz = Driver_PoseReset(pz);
			pz.actorRoot = a_root;
			std::string missing, wrongParent, extra;
			for (int i = 0; i < Rider::kLTwist1; ++i) {
				const RE::BSFixedString name(cfg.boneNames[i].c_str());
				pz.bones[i] = a_root->GetObjectByName(name);
			}
			// the twists and the fingers are optional: without them the pose still runs, with the animation's. They are looked up
			// in the bone tree itself: asking for them by name makes the game create a node for each (see PoseLocal).
			const auto tree = FindBoneTree(a_root, 0);
			std::string fingerProblem, twistProblem;
			int         flatCount = 0, nodeCount = 0;
			for (int i = Rider::kLTwist1; i < Rider::kBoneCount; ++i) {
				const int par = Rider::DefaultParent(i);
				pz.flat[i] = nullptr;
				const RE::BSFixedString nm(cfg.boneNames[i].c_str());
				const RE::BSFixedString pnm(cfg.boneNames[par].c_str());
				if (tree && tree->bone) {
					for (int k = 0; k < tree->boneCount; ++k) {
						auto& fb = tree->bone[k];
						if (fb.name == nm && fb.parent >= 0 && fb.parent < tree->boneCount && tree->bone[fb.parent].name == pnm) {
							pz.flat[i] = &fb;
							flatCount += i >= Rider::kLF11 ? 1 : 0;
							nodeCount += fb.node ? 1 : 0;
							break;
						}
					}
				}
				if (pz.flat[i]) {
					continue;
				}
				// a skeleton without the tree, or without this bone in it: an ordinary node
				pz.bones[i] = a_root->GetObjectByName(nm);
				if (!pz.bones[i] || !pz.bones[i]->parent || pz.bones[i]->parent != pz.bones[par]) {
					(i < Rider::kLF11 ? twistProblem : fingerProblem) += " " + cfg.boneNames[i];
					if (i < Rider::kLF11) {
						pz.bones[i] = nullptr;  // not where expected: leave it to the animation
					}
				}
			}
			REX::INFO("rider pose: bone tree {} ({} bones), {} finger bones found in it; {} of the fingers and twists have a node of their own",
				tree ? "found" : "NOT found", tree ? tree->boneCount : 0, flatCount, nodeCount);
			REX::INFO("rider pose: upper arm twist bones {}{}", twistProblem.empty() ? "all 4 found" : "missing or not where expected:", twistProblem);
			// build 78, reads only: the Pip-Boy's bone, under the left forearm's last bone (WatchPipBoy). Not asked for by name: that would
			// make the game create a node for it.
			if (tree && tree->bone) {
				const RE::BSFixedString pip("PipboyBone");
				const RE::BSFixedString fore(cfg.boneNames[Rider::kLFore3].c_str());
				for (int k = 0; k < tree->boneCount && !pz.pipBone; ++k) {
					auto& fb = tree->bone[k];
					if (fb.name == pip && fb.parent >= 0 && fb.parent < tree->boneCount && tree->bone[fb.parent].name == fore) {
						pz.pipBone = &fb;
					}
				}
			}
			REX::INFO("Pip-Boy (reads only): its bone {}", pz.pipBone ? std::format("found in the bone tree, under {}", cfg.boneNames[Rider::kLFore3]) : std::string("NOT found in the bone tree"));
			for (int side = 0; side < 2; ++side) {  // build 179: her toe joints; without them her feet stay stiff while she gets on
				const int                parent = side == 0 ? Rider::kLFoot : Rider::kRFoot;
				const RE::BSFixedString  name(side == 0 ? "LLeg_Toe1" : "RLeg_Toe1"), foot(cfg.boneNames[parent].c_str());
				auto&                    toe = pz.toes[side];
				for (int k = 0; tree && tree->bone && k < tree->boneCount && !toe.flat; ++k) {
					auto& fb = tree->bone[k];
					if (fb.name == name && fb.parent >= 0 && fb.parent < tree->boneCount && tree->bone[fb.parent].name == foot) {
						toe.flat = &fb;
					}
				}
				if (!toe.flat && !tree) {
					toe.node = a_root->GetObjectByName(name);
					if (toe.node && toe.node->parent != pz.bones[parent]) {
						toe.node = nullptr;
					}
				}
			}
			REX::INFO("getting on: her toe joints {}", pz.toes[0].flat && pz.toes[1].flat ? "found in the bone tree" : pz.toes[0].node && pz.toes[1].node ? "found" : "NOT found, her feet stay stiff");
			pz.fingers = fingerProblem.empty();
			if (!pz.fingers) {
				for (int i = Rider::kLF11; i < Rider::kBoneCount; ++i) {
					const int par = Rider::DefaultParent(i);
					const auto b = pz.bones[i];
					REX::WARN("  finger bone '{}': {}, parent '{}' (expected '{}' = {})", cfg.boneNames[i], b ? "found" : "NOT FOUND",
						b && b->parent ? b->parent->name.c_str() : "-", cfg.boneNames[par],
						pz.bones[par] ? "found" : "not found");
					if (i > Rider::kLF11 + 2) {
						break;  // a few are enough
					}
				}
			}
			for (int k = 0; k < 2; ++k) {
				const auto& nm = k == 0 ? cfg.camBone1 : cfg.camBone2;
				pz.camBones[k] = nm.empty() ? nullptr : a_root->GetObjectByName(RE::BSFixedString(nm.c_str()));
				pz.camWritten[k] = false;
				REX::INFO("camera bone '{}': {}", nm, pz.camBones[k] ? "found" : "NOT FOUND");
			}
			if (!pz.fingers) {
				for (int i = Rider::kLF11; i < Rider::kBoneCount; ++i) {
					pz.bones[i] = nullptr;
					pz.flat[i] = nullptr;
				}
				REX::WARN("rider pose: finger bones missing or not where expected [{}]; hands will not grip", fingerProblem);
			}
			for (int i = 0; i < Rider::kLTwist1; ++i) {
				if (!pz.bones[i]) {
					missing += " " + cfg.boneNames[i];
				}
			}
			for (int i = 0; i < Rider::kLTwist1 && missing.empty(); ++i) {
				const int par = Rider::DefaultParent(i);
				if (par < 0) {
					continue;
				}
				auto& between = pz.between[i];
				if (!FindBetween(pz.bones[i], pz.bones[par], between)) {
					wrongParent += " " + cfg.boneNames[i];
				}
				if (between.count) {
					const auto step = StepOf(between);
					extra += std::format("{}{} on", extra.empty() ? "" : "; ", cfg.boneNames[i]);
					for (int k = 0; k < between.count; ++k) {
						extra += std::format(" {}", between.node[k]->name.c_str());
					}
					if (step.t.Length() > 0.01f || std::fabs(step.s - 1.0f) > 0.001f || step.R.m[0][0] + step.R.m[1][1] + step.R.m[2][2] < 2.9999f) {
						extra += std::format(" (moves it by {:.2f} units, size {:.3f}, turn {:.4f})", step.t.Length(), step.s, step.R.m[0][0] + step.R.m[1][1] + step.R.m[2][2]);
					}
				}
			}
			pz.ok = missing.empty() && wrongParent.empty() && pz.bones[Rider::kCOM]->parent;
			if (!extra.empty()) {
				REX::INFO("rider pose: a skeleton of another mod's, with bones of its own between hers: {}", extra);
			}
			if (pz.ok) {
				REX::INFO("rider pose: all {} body bones found on the player's skeleton{}", static_cast<int>(Rider::kLTwist1),
					pz.fingers ? " (and the 30 finger bones)" : "");
			} else {
				REX::WARN("rider pose disabled for this body: missing bones [{}], unexpected parents [{}]", missing, wrongParent);
			}
			return pz.ok;
		}

		// a bone's rotation at rest, from the table (RestPose.inc); a_mode as Pose::restMode
		Mat3 RestRotation(int a_bone, int a_mode)
		{
			Mat3 m;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					m.m[r][c] = Rider::kRestRot[a_bone][a_mode == 0 ? r * 3 + c : c * 3 + r];
				}
			}
			return m;
		}

		// which way her upper body points: the secondary motion from UpdatePose
		Vec3 TorsoUp(const Mat3& a_bike)
		{
			const auto& pz = S().pose;
			const Vec3  Z{ 0, 0, 1 };
			Vec3        fH = a_bike.Col(1);
			fH.z = 0.0f;
			fH = fH.Length() > 1e-3f ? fH.Normalized() : Vec3{ 0, 1, 0 };
			const Vec3 rH = VMath::Cross(fH, Z);
			return Z * std::cos(pz.roll) + rH * std::sin(pz.roll) + fH * pz.rollPitch;
		}

		// ------------------------------------------------------------------ getting on, seen as a movement (build 179, MountMove.h)
		// Arli: "If you are in first person, it cuts to show the animation, then back to first person", as the game does with power armor. For the game she
		// is on the seat from the first moment, as always; her drawn body comes out of the movement until it has gone over into the riding pose. The bike stands
		// still meanwhile, the engine is off, and the first core, a foot on the ground and the companion come after it. Ends with the ride, however that ends.

		RE::NiTransform* ToeLocal(int a_side)
		{
			auto& toe = S().pose.toes[a_side];
			return toe.flat ? toe.flat->node ? &toe.flat->node->local : &toe.flat->local : toe.node ? &toe.node->local : nullptr;
		}

		void PoseToes(const Mat3 (&a_turn)[2], float a_share)
		{
			for (int side = 0; side < 2; ++side) {
				auto&      toe = S().pose.toes[side];
				const auto local = ToeLocal(side);
				if (!local) {
					continue;
				}
				if (!toe.haveWritten || !SameTransform(*local, toe.written)) {
					toe.anim = *local;  // the game has written it since
				}
				auto x = ToXf(toe.anim);
				x.R = VMath::Slerp(Rider::ToQuat(x.R), Rider::ToQuat(a_turn[side]), a_share).ToMat3();
				*local = FromXf(x, toe.anim);
				toe.written = *local;
				toe.haveWritten = true;
			}
		}

		void GiveToesBack()
		{
			for (int side = 0; side < 2; ++side) {
				auto& toe = S().pose.toes[side];
				if (const auto local = toe.haveWritten ? ToeLocal(side) : nullptr; local && SameTransform(*local, toe.written)) {
					*local = toe.anim;
				}
				toe.haveWritten = false;
			}
		}

		// Build 181: the bike's model as it stands without the tilt of a stop (its mesh is drawn tipped then, FootDown.h)
		Rider::Xf UprightBike(const RE::NiAVObject* a_root)
		{
			const auto& v = S().vehicle;
			auto        x = ToXf(a_root->world);
			if (v.StandTilt() != 0.0f) {
				const Mat3 back = v.BalancedRotation().ToMat3() * v.RenderRotation().ToMat3().Transposed();
				x.t = v.BalancedPosition() * kUnitsPerMetre + back * (x.t - v.RenderPosition() * kUnitsPerMetre);
				x.R = back * x.R;
			}
			return x;
		}

		// Build 234: the same from the physics alone, for a model that hasn't been put there yet
		Rider::Xf BalancedBike()
		{
			const auto& v = S().vehicle;
			const Mat3  R = BodyRotation(v.BalancedRotation());
			Rider::Xf   x;
			x.R = ModelRotation(R);
			x.t = (v.BalancedPosition() + R * Vec3{ 0, 0, Cfg().visualOffsetZ }) * kUnitsPerMetre;
			return x;
		}

		// Whether there is room to get on this way (build 181: or off): ground under each of her steps, near enough to where the bike's wheels stand (a_ground: how high, units), and
		// nothing solid where she starts, between there and the seat, or over her head. Why not, or nothing.
		const char* NoRoomToGetOn(const MountMove::Move& a_move, const Rider::Xf& a_bike, MountMove::Ground& a_ground)
		{
			const auto at = [&](float a_x, float a_y, float a_z) { return Apply(a_bike, { a_x, a_y, a_z }) / kUnitsPerMetre; };  // the bike's model (x left, y back, units) in the world
			const auto clear = [&](const Vec3& a_from, const Vec3& a_to) { return !CastRay(a_from, a_to).hit.hit; };
			const auto& steps = a_move.stands;
			for (std::size_t i = 0; i < steps.size(); ++i) {
				constexpr float kAbove = 50.0f;
				const auto      g = CastRay(at(steps[i].x, steps[i].y, kAbove), at(steps[i].x, steps[i].y, -40.0f));
				if (!g.hit.hit) {
					return "no ground there";
				}
				a_ground[i] = kAbove - g.hit.distance * kUnitsPerMetre / (a_bike.s != 0.0f ? a_bike.s : 1.0f);
				if (g.hit.normal.z < 0.7f) {
					return "too steep there";
				}
				if (a_ground[i] > MountMove::kHighest) {
					return "too high there, or something stands there";
				}
				if (a_ground[i] < MountMove::kLowest) {
					return "too low there";
				}
				if (i && std::fabs(a_ground[i] - a_ground[i - 1]) > MountMove::kStep) {
					return "too uneven there";
				}
			}
			const Vec3  first = a_move.frames.front().hips;
			const Vec3  seat = V3(Cfg().pelvisModel);
			const float dx = first.x - seat.x, dy = first.y - seat.y, away = std::hypot(dx, dy);
			const float ox = first.x + dx / away * 18.0f, oy = first.y + dy / away * 18.0f;  // her back there
			for (const float z : { 85.0f, 110.0f }) {
				if (!clear(at(seat.x, seat.y, z), at(ox, oy, z))) {
					return "something is in the way there";
				}
			}
			if (!clear(at(steps.back().x, steps.back().y, 32.0f), at(steps.front().x, steps.front().y, 32.0f))) {
				return "something low is in the way there";
			}
			if (!clear(at(first.x, first.y, 60.0f), at(first.x, first.y, 130.0f)) || !clear(at(seat.x, seat.y, 85.0f), at(seat.x, seat.y, 135.0f))) {
				return "no headroom";
			}
			// getting off she stays there, facing the way the bike does: nothing close in front of her or behind her, and nothing between her and the side
			if (a_move.rootX != 0.0f) {
				for (const float z : { 35.0f, 95.0f }) {
					const Vec3 middle = at(a_move.rootX, a_move.rootY, z);
					const float out = a_move.rootX > 0.0f ? 24.0f : -24.0f;
					if (!clear(middle, at(a_move.rootX, a_move.rootY - 24.0f, z)) || !clear(middle, at(a_move.rootX, a_move.rootY + 24.0f, z)) || !clear(middle, at(a_move.rootX + out, a_move.rootY, z))) {
						return "something is too close there";
					}
				}
			}
			return nullptr;
		}

		// getting on begins, from where she stands (m): the movement from that side, or the next one there is room for; false: at once, as up to build 178
		bool StartMountMove(const Vec3& a_her)
		{
			auto&      s = S();
			const auto ref = CrateRef();
			const auto root = ref ? ref->Get3D() : nullptr;
			if (!Holotape::MountAnimations() || !Cfg().poseEnabled || !root || !MountMove::Get(0)) {
				return false;
			}
			const auto  bike = UprightBike(root);  // build 234: parked it leans on its stand
			const Vec3  her = bike.R.Transposed() * (a_her * kUnitsPerMetre - bike.t) / (bike.s != 0.0f ? bike.s : 1.0f) / kUnitsPerMetre;
			std::string said;
			for (const int way : MountMove::Order(-her.x, -her.y)) {
				const auto&       move = *MountMove::Get(way);
				MountMove::Ground ground{};
				if (const char* why = NoRoomToGetOn(move, bike, ground)) {
					said += std::format("; not {}: {}", MountMove::Name(way), why);
					continue;
				}
				const bool fights = Player()->IsInCombat();  // build 209 (Arli): as fast as getting off then
				s.mount.move = &move;
				s.mount.way = way;
				s.mount.ground = ground;
				s.mount.rate = fights ? MountMove::kInAFight : 1.0f;
				std::string high;
				for (std::size_t i = 0; i < move.stands.size(); ++i) {
					high += std::format(" {:+.0f}", ground[i] / kUnitsPerMetre * 100.0f);
				}
				EnterThirdPerson();
				REX::INFO("getting on {} ({:.1f} s{}): she stood {:.1f} m to the {} and {:.1f} m {} of the bike's middle; the ground at her steps{} cm against the wheels'{}", MountMove::Name(way),
					move.length / s.mount.rate, fights ? ", faster in a fight" : "", std::fabs(her.x), her.x > 0.0f ? "left" : "right", std::fabs(her.y), her.y > 0.0f ? "behind" : "ahead", high, said);
				return true;
			}
			REX::INFO("getting on at once: no room for a movement{}", said);
			return false;
		}

		// where she stands once she's off (m)
		Vec3 GetOffSpot(const Rider::Xf& a_bike)
		{
			const auto& m = S().mount;
			Vec3        at = Apply(a_bike, { m.move->rootX, m.move->rootY, 0.0f }) / kUnitsPerMetre;
			at.z = m.spotZ;
			return at;
		}

		// Build 181 (Arli: "Do you think the side mount will work in reverse for getting off?"): getting off, seen as a movement, on the side where her foot is down, or
		// her left; the other side if there is no room there. Only by the button and with the bike all but standing (the handbrake stops it at once). For the game she is on
		// the seat until the end, as getting on; then she's put where the movement has brought her, in the pose the game has her stand in there. False: at once, as up to
		// build 180, and so is everything else that takes her off the bike (it breaks a movement off). The companion gets off first: her leg swings over the tail.
		bool StartGetOff(const char* a_why)
		{
			auto&      s = S();
			const auto ref = CrateRef();
			const auto root = ref ? ref->Get3D() : nullptr;
			if (!Holotape::MountAnimations() || !Cfg().poseEnabled || !root || !MountMove::Get(MountMove::kOffLeft) || Inserting() || GettingOnOrOff()) {
				return false;
			}
			constexpr float kStandsBelow = 1.5f;  // m/s
			if (s.vehicle.SpeedMS() > kStandsBelow || s.vehicle.WheelsInContact() < s.vehicle.NumWheels()) {
				REX::INFO("getting off at once: the bike is still moving, {:.1f} km/h, {} of its wheels on the ground", s.vehicle.SpeedMS() * 3.6f, s.vehicle.WheelsInContact());
				return false;
			}
			const auto  bike = UprightBike(root);
			const int   down = s.stand.foot.side;
			const int   first = down == 1 ? MountMove::kOffRight : MountMove::kOffLeft;
			std::string said;
			for (const int way : { first, first == MountMove::kOffLeft ? int(MountMove::kOffRight) : int(MountMove::kOffLeft) }) {
				const auto&       move = *MountMove::Get(way);
				MountMove::Ground ground{};
				const char*       why = NoRoomToGetOn(move, bike, ground);
				Vec3              at = Apply(bike, { move.rootX, move.rootY, 0.0f }) / kUnitsPerMetre;
				if (!why) {
					const auto g = CastRay(at + Vec3{ 0, 0, 0.7f }, at - Vec3{ 0, 0, 0.6f });
					if (!g.hit.hit || g.hit.normal.z < 0.7f) {
						why = "no ground to stand on";
					} else {
						at.z = g.hit.point.z;
						why = WaterAt({ at.x, at.y, at.z + 0.05f }) - at.z >= SwimsFrom() * HerHeight() ? "the water is too deep to stand in" : nullptr;
					}
				}
				if (why) {
					said += std::format("; not {}: {}", MountMove::Name(way), why);
					continue;
				}
				const bool fights = Player()->IsInCombat();
				s.mount = {};
				s.mount.move = &move;
				s.mount.way = way;
				s.mount.ground = ground;
				s.mount.off = true;
				s.mount.why = a_why;
				s.mount.t = move.length;
				s.mount.rate = fights ? MountMove::kInAFight : 1.0f;
				s.mount.spotZ = at.z;
				std::string high;
				for (std::size_t i = 0; i < move.stands.size(); ++i) {
					high += std::format(" {:+.0f}", ground[i] / kUnitsPerMetre * 100.0f);
				}
				REX::INFO("getting off {} ({}, {:.1f} s{}): {}; the ground at her steps{} cm against the wheels', she'll stand at ({:.1f}, {:.1f}, {:.1f}) m{}", MountMove::Name(way), a_why, move.length / s.mount.rate,
					fights ? ", faster in a fight" : "", down < 0 ? "both feet on the pegs" : down == 0 ? "her left foot is down" : "her right foot is down", high, at.x, at.y, at.z, said);
				PassengerOff(a_why, Off::kBeside, &at);
				EnterThirdPerson();
				return true;
			}
			REX::INFO("getting off at once: no room for a movement{}", said);
			return false;
		}

		// Build 181, reads only: her hips and feet in the world, as last posed
		bool WhereSheStands(Vec3 (&a_at)[3])
		{
			const auto& pz = S().pose;
			const auto  player = Player();
			const auto  root = player ? player->Get3D(false) : nullptr;
			if (!pz.ok || !root || root != pz.actorRoot) {
				return false;
			}
			int n = 0;
			for (const int i : { int(Rider::kPelvis), int(Rider::kLFoot), int(Rider::kRFoot) }) {
				if (!pz.flat[i] && !pz.bones[i]) {
					return false;
				}
				a_at[n++] = FromNi((pz.flat[i] ? pz.flat[i]->world : pz.bones[i]->world).translate);
			}
			return true;
		}

		// the frames after the movement of getting off: how near the game's own pose of her begins to where the movement left her
		void NoteStood()
		{
			auto& w = S().stood;
			Vec3  now[3];
			if (w.frames <= 0) {
				return;
			}
			--w.frames;
			if (S().riding || !WhereSheStands(now)) {
				w.frames = 0;
				return;
			}
			REX::INFO("getting off: {} the game has her hips {:.1f} units from where the movement left them ({:+.1f} up), her feet {:.1f} and {:.1f}", w.frames == 2 ? "one frame later" : w.frames == 1 ? "two" : "three",
				(now[0] - w.at[0]).Length(), now[0].z - w.at[0].z, (now[1] - w.at[1]).Length(), (now[2] - w.at[2]).Length());
		}

		// each frame, before anything reads her controls
		void UpdateMountMove(float a_dt)
		{
			NoteStood();
			auto& s = S();
			auto& m = s.mount;
			if (!m.move) {
				return;
			}
			m.t += (m.off ? -a_dt : a_dt) * m.rate;
			const bool over = s.riding && (m.off ? m.t <= 0.0f : m.t >= m.move->length);
			if (s.riding && !over) {
				return;
			}
			REX::INFO("getting {}: {} after {:.2f} s, drawn {} times; at most a leg {:.1f} and an arm {:.1f} units short", m.off ? "off" : "on", !over ? "broken off, the ride is over" : m.off ? "she stands" : "she sits",
				(m.off ? m.move->length - m.t : m.t) / m.rate, m.drawn, m.legShort, m.armShort);
			const auto  ref = CrateRef();
			const auto  root = ref ? ref->Get3D() : nullptr;
			const bool  off = m.off;
			const char* why = m.why;
			const bool  placed = over && off && root;
			const Vec3  spot = placed ? GetOffSpot(UprightBike(root)) + Vec3{ 0, 0, 0.02f } : Vec3{};
			m = {};
			GiveToesBack();
			if (!over) {
				return;  // what ended the ride has given her view back
			}
			s.getOff = {};  // Activate held all the while doesn't get her off again
			if (const auto cam = Camera(); cam && cam->QCameraEquals(RE::CameraState::kFirstPerson)) {
				s.switchedToThirdPerson = false;  // the player has gone back to first person already
			}
			if (off) {  // build 181: now she's off for the game too, and her view is given back there
				s.stood.frames = placed && WhereSheStands(s.stood.at) ? 3 : 0;
				Dismount(why, placed ? &spot : nullptr);
				return;
			}
			RestoreCamera();
			TryInsertCore("getting on");
		}

		// where the pose is computed and written; a_point 0 = after animation update, 1 = camera, 2 = post-animation callback,
		// 3 = at the end of our frame step, with the bike and her in place (build 21, always on; not a PosePoints bit)
		void ApplyRiderPose(int a_point)
		{
			auto&       s = S();
			auto&       pz = s.pose;
			const auto& cfg = Cfg();
			if (!cfg.poseEnabled || (a_point != 3 && !(cfg.posePoints & (1 << a_point))) || !s.riding) {
				return;
			}
			if (std::this_thread::get_id() != s.mainThread) {
				++pz.offThread[a_point];
				return;
			}
			if (pz.seqN < 22) {
				pz.seq[pz.seqN++] = static_cast<char>('0' + a_point);
			}
			const auto player = Player();
			const auto root = player ? player->Get3D(false) : nullptr;
			if (!root) {
				return;
			}
			if (root != pz.actorRoot && !FindPoseBones(root)) {
				return;
			}
			if (!pz.ok) {
				return;
			}

			// diagnosis: are the tree-only fingers still attached to the hands we posed last frame?
			for (int side = 0; side < 2 && pz.haveWritten; ++side) {
				const auto fb = pz.flat[side == 0 ? Rider::kLF21 : Rider::kRF21];
				const auto hand = pz.bones[side == 0 ? Rider::kLHand : Rider::kRHand];
				if (fb && hand) {
					const auto& a = fb->world.translate;
					const auto& b = hand->world.translate;
					const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
					pz.fingerGap[side] = std::max(pz.fingerGap[side], d);
				}
			}
			// the animation pose: whatever changed since our last write came from the game
			bool fresh = false;
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				const auto cur = PoseLocal(i);
				if (cur && (!pz.haveWritten || !SameTransform(*cur, pz.written[i]))) {
					pz.anim[i] = *cur;
					fresh = true;
				}
			}
			if (fresh && pz.haveWritten) {
				++pz.overwritten[a_point];
			}

			// skeleton root (COM's parent) placed from the player's position and heading as we just set them
			const auto  comParent = pz.bones[Rider::kCOM]->parent;
			Rider::Xf   A = ToXf(root->world);
			const auto  P = ToXf(comParent->world);
			const float as = A.s != 0.0f ? A.s : 1.0f;
			Rider::Xf   rel;
			rel.R = A.R.Transposed() * P.R;
			rel.t = A.R.Transposed() * (P.t - A.t) / as;
			rel.s = P.s / as;
			Rider::Xf A2 = A;
			A2.t = FromNi(player->data.location);
			A2.R = Quat::AxisAngle({ 0, 0, 1 }, -player->data.angle.z).ToMat3();
			{
				const float gap = (A2.t - A.t).Length();
				pz.rootGap = std::max(pz.rootGap, gap);
				// the skeleton is drawn under the actor's 3D root: build the pose on that root, so the rider can't
				// slide along the bike when the root is a frame behind the position (unless it's far off, e.g. on mount)
				if (cfg.rootFromActor3D && gap < 100.0f) {
					A2 = A;
				}
			}
			if (s.riding && !pz.rootChecked) {
				pz.rootChecked = true;
				Mat3 d = A2.R.Transposed() * A.R;
				REX::INFO("rider pose: actor root vs position/heading: {:.2f} units, rotation trace {:.4f} (3 = same)",
					(A2.t - A.t).Length(), d.m[0][0] + d.m[1][1] + d.m[2][2]);
			}
			Rider::Skeleton sk;
			sk.root.R = A2.R * rel.R;
			sk.root.t = A2.t + A2.R * (rel.t * as);
			sk.root.s = as * rel.s;
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				sk.parent[i] = Rider::DefaultParent(i);
				sk.local[i] = (pz.bones[i] || pz.flat[i]) ? ToXf(pz.anim[i]) : Rider::Xf{};
			}
			// solve from the rest pose (rotations from skeleton.nif, bone offsets from the live skeleton) so the
			// game's idles (Pip-Boy glance, weight shifts) don't leak into the riding pose. Build 79b: COM too. Up to build 79 her
			// hips kept the game's animation: seen from outside its standing idle tilted her about 4.3 deg back (and swayed her a
			// little), seen through her eyes it was the rest pose, so she sat further forward there. The tilt is now a setting
			// (Params::hipsBackDeg, [Rider] HipsBackDeg), the same in both views.
			auto standing = sk.local;  // the game's own pose of her, as she'd stand
			if (cfg.poseFromRest && std::size(Rider::kRestRot) == Rider::kBoneCount) {
				if (pz.restMode < 0) {
					float score[2]{};
					for (const int i : { Rider::kLThigh, Rider::kRThigh, Rider::kSpine1, Rider::kChest, Rider::kLUpper, Rider::kRUpper, Rider::kLCalf }) {
						for (int mode = 0; mode < 2; ++mode) {
							const Mat3 d = RestRotation(i, mode).Transposed() * sk.local[i].R;
							score[mode] += d.m[0][0] + d.m[1][1] + d.m[2][2];
						}
					}
					pz.restMode = score[1] > score[0] ? 1 : 0;
					REX::INFO("rider pose: rest pose table matches the live skeleton {} (score {:.2f} vs {:.2f} of 21)",
						pz.restMode == 0 ? "as stored" : "transposed", score[pz.restMode], score[1 - pz.restMode]);
				}
				for (int i = Rider::kCOM; i < Rider::kBoneCount; ++i) {
					if (pz.bones[i] || pz.flat[i]) {
						sk.local[i].R = RestRotation(i, pz.restMode);
					}
				}
			}
			std::array<Rider::Xf, Rider::kLTwist1> step{};
			for (int i = 0; i < Rider::kLTwist1; ++i) {  // build 182
				if (pz.between[i].count) {
					step[i] = StepOf(pz.between[i]);
					standing[i] = ExtraBones::Put(step[i], standing[i]);
					sk.local[i] = ExtraBones::Put(step[i], sk.local[i]);
				}
			}

			// targets from the bike as it is drawn this frame
			if (s.riding) {
				const auto ref = CrateRef();
				const auto bikeRoot = ref ? ref->Get3D() : nullptr;
				if (bikeRoot) {
					const auto      bike = ToXf(bikeRoot->world);
					const bool      split = s.parts.found && s.parts.root == bikeRoot;
					const Rider::Xf fork = split ? ToXf(s.parts.fork->world) : bike;
					const Vec3      forkBase = split ? FromNi(s.parts.forkT) : Vec3{};
					Rider::Targets  t;
					t.root = sk.root;
					t.bike = BodyRotation(s.vehicle.RenderRotation());
					t.pelvis = Apply(bike, V3(cfg.pelvisModel));
					{
						// secondary motion from UpdatePose
						t.torsoUp = TorsoUp(t.bike);
						t.pelvisLift = pz.lift * kUnitsPerMetre;
						t.extraLeanDeg = pz.lean + pz.speedLean;
						t.headYawDeg = pz.headYaw;
						t.torsoYawDeg = pz.torsoYaw;
						t.barTurn = fork.R * bike.R.Transposed();  // her upper body follows the handlebars as drawn
						t.along = pz.along;                        // build 205
					}
					if (const auto& f = s.stand; f.have && f.foot.side >= 0) {  // build 160
						t.footDown[f.foot.side] = f.foot.down;
						t.footAt[f.foot.side] = Apply(bike, f.at);
						t.footUp[f.foot.side] = bike.R * f.up;
						t.footPlanted[f.foot.side] = f.foot.planted;
						if (f.foot.swing >= 0.0f) {  // build 165
							t.footSwing[f.foot.side] = f.foot.swing;
							t.footFrom[f.foot.side] = Apply(bike, f.foot.From());
							t.footGoing[f.foot.side] = bike.R * f.foot.Going() * bike.s;
							t.footLeft[f.foot.side] = bike.R * f.foot.Foot();
						}
					}
					for (int side = 0; side < 2; ++side) {
						const float m = side == 0 ? 1.0f : -1.0f;  // the left side is model +X
						const Vec3  grip{ cfg.gripModel[0] * m, cfg.gripModel[1], cfg.gripModel[2] };
						const Vec3  axis{ cfg.gripAxisModel[0] * m, cfg.gripAxisModel[1], cfg.gripAxisModel[2] };
						const Vec3  peg{ cfg.pegModel[0] * m, cfg.pegModel[1], cfg.pegModel[2] };
						t.grip[side] = Apply(fork, grip - forkBase);
						t.gripAxis[side] = fork.R * axis;
						t.peg[side] = Apply(bike, peg);
						pz.solveGrip[side] = t.grip[side];
					}
					pz.solveFork = fork;
					pz.haveGrip = true;
					Rider::Params pr;
					pr.upright = cfg.poseUpright;
					pr.leanForwardDeg = cfg.poseLeanDeg;
					pr.headLevel = cfg.poseHeadLevel;
					pr.fingerDownDeg = cfg.poseFingerDownDeg;
					pr.wristBack = cfg.poseWristBack;
					pr.palmGap = cfg.posePalmGap;
					pr.ankleUp = cfg.poseAnkleUp;
					pr.ankleBack = cfg.poseAnkleBack;
					pr.kneeOut = cfg.poseKneeOut;
					pr.elbowOut = cfg.poseElbowOut;
					pr.fingers = pz.fingers;
					pr.fingerTipBendDeg = cfg.poseFingerTipBendDeg;  // build 81
					pr.thumbBendDeg = cfg.poseThumbBendDeg;
					pr.clavicleDownDeg = cfg.clavicleDownDeg;
					pr.clavicleBackDeg = cfg.clavicleBackDeg;
					pr.hipsBackDeg = cfg.poseFromRest ? cfg.poseHipsBackDeg : 0.0f;  // on the animation's own hips it would come twice
					const auto r = Rider::Solve(sk, t, pr);
					if (auto& f = s.stand.foot; f.planted) {  // build 165: how it stands, as the bike sees it: whether it still reaches, and where its swing begins
						const Mat3 back = bike.R.Transposed();
						f.Posed(back * (r.ankle[f.side] - bike.t) / (bike.s != 0.0f ? bike.s : 1.0f), back * r.foot[f.side], back * r.heelAxis[f.side], { r.heelUp[f.side], r.heelReaches[f.side] });
					}
					pz.along = r.along;
					pz.maxAlong = std::max(pz.maxAlong, r.along);
					pz.pose = r.local;
					if (auto& m = s.mount; m.move) {  // build 179: she is still getting on (or, build 181, off)
						MountMove::Posed on;
						const auto       upright = UprightBike(bikeRoot);
						// build 234: the bike leans on its stand, or comes up from it, with the bars turned: her hands stay on it as it is drawn
						const MountMove::Drawn  drawn{ bike, fork, forkBase };
						const MountMove::Drawn* leans = split && s.parked.stand.stands.ok ? &drawn : nullptr;
						if (m.off) {  // build 181: getting off, into the pose the game has her in, there where she'll stand
							const Mat3 heading = Quat::AxisAngle({ 0, 0, 1 }, -player->data.angle.z).ToMat3();
							MountMove::Standing there;
							there.root.R = heading * rel.R;
							there.root.t = GetOffSpot(upright) * kUnitsPerMetre + heading * (rel.t * as);
							there.root.s = as * rel.s;
							there.local = standing;
							if (!m.looked) {
								m.looked = true;
								if (const auto& f = s.stand.foot; f.planted && f.side == m.move->stands.back().foot) {
									auto now = sk;
									now.local = r.local;
									now.UpdateWorld(0);
									m.foot = upright.R.Transposed() * (MountMove::Ball(now, f.side) - upright.t) / (upright.s != 0.0f ? upright.s : 1.0f);
									m.footDown = true;
								}
							}
							on = MountMove::PoseOff(sk, *m.move, m.ground, m.t, upright, r.local, there, m.footDown ? &m.foot : nullptr, leans);
						} else {
							const bool onStand = s.parked.stand.Lean() != 0.0f;  // (a foot goes down only once it's up from it)
							on = MountMove::Pose(sk, *m.move, m.ground, m.t, onStand ? upright : bike, r.local, leans);
						}
						pz.pose = on.local;
						PoseToes(on.toe, on.toeShare);
						m.legShort = std::max(m.legShort, on.legShort);
						m.armShort = std::max(m.armShort, on.armShort);
						m.drawn += a_point == 3 ? 1 : 0;
					}
					pz.havePose = true;
					++pz.solved;
					for (int k = 0; k < 2; ++k) {
						pz.armShort[k] = std::max(pz.armShort[k], r.armReachShort[k]);
						pz.legShort[k] = std::max(pz.legShort[k], r.legReachShort[k]);
						pz.lastArmShort[k] = r.armReachShort[k];
						pz.lastLegShort[k] = r.legReachShort[k];
					}
				}
			}
			if (!pz.havePose) {
				return;
			}

			// write the riding pose (build 54: at once; up to 53 it faded in over 0.3 s, and she sank onto the seat from standing on it)
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				const auto local = PoseLocal(i);
				if (!local) {
					continue;
				}
				*local = FromXf(i < Rider::kLTwist1 && pz.between[i].count ? ExtraBones::Off(step[i], pz.pose[i]) : pz.pose[i], *local);
				pz.written[i] = *local;
			}
			pz.haveWritten = true;
			RE::NiTransform rootT = comParent->world;
			rootT = FromXf(sk.root, rootT);
			PropagateWorld(pz.bones[Rider::kCOM], rootT, cfg.renderTranspose);
			// bones in the tree: world = parent world * local (parents come first in the bone order)
			for (int i = Rider::kLTwist1; i < Rider::kBoneCount; ++i) {
				if (auto fb = pz.flat[i]) {
					const int  par = Rider::DefaultParent(i);
					const auto& pw = pz.flat[par] ? pz.flat[par]->world : pz.bones[par]->world;
					fb->world = ComposeWorld(pw, *PoseLocal(i), cfg.renderTranspose);
					if (fb->node) {
						fb->node->world = fb->world;
					}
				}
			}
			for (int side = 0; side < 2; ++side) {  // build 179: her toe joints, if they are in the tree as well
				if (const auto fb = pz.toes[side].flat; fb && pz.toes[side].haveWritten) {
					fb->world = ComposeWorld(pz.bones[side == 0 ? Rider::kLFoot : Rider::kRFoot]->world, *ToeLocal(side), cfg.renderTranspose);
					if (fb->node) {
						fb->node->world = fb->world;
					}
				}
			}
			++pz.applied[a_point];
			NotePosed();
			if (a_point != 3) {
				LowerCameraBones(true);  // as before build 21: relative to their parent, which the game's last refresh still moves
			}
		}

		// ------------------------------------------------------------------ what is drawn (diagnostics, build 21; reads only)

		// hips, hands, feet and the tips of both index fingers: where they are in the bike's frame (units)
		bool PointsOnBike(std::array<Vec3, 7>& a_out, std::array<bool, 7>& a_have)
		{
			static constexpr int kPoints[7]{ Rider::kPelvis, Rider::kLHand, Rider::kRHand, Rider::kLFoot, Rider::kRFoot, Rider::kLF23, Rider::kRF23 };
			const auto& pz = S().pose;
			const auto  ref = CrateRef();
			const auto  bikeRoot = ref ? ref->Get3D() : nullptr;
			if (!bikeRoot || !pz.ok) {
				return false;
			}
			const auto  B = ToXf(bikeRoot->world);
			const float bs = B.s != 0.0f ? B.s : 1.0f;
			for (int k = 0; k < 7; ++k) {
				const int i = kPoints[k];
				a_have[k] = pz.flat[i] || pz.bones[i];
				if (a_have[k]) {
					a_out[k] = B.R.Transposed() * (FromNi((pz.flat[i] ? pz.flat[i]->world : pz.bones[i]->world).translate) - B.t) / bs;
				}
			}
			return true;
		}

		// right after a pose pass: where she was put on the bike
		void NotePosed()
		{
			auto& pz = S().pose;
			pz.haveOnBike = S().riding && PointsOnBike(pz.onBike, pz.onBikeHave);
		}

		// Build 78, reads only: how the Pip-Boy on her left wrist moved between two drawn frames (Arli saw it shake a little while riding).
		// The middle of its screen, in four frames: her forearm's last bone (where the model was drawn, and where its bone alone puts it),
		// her hand, and the bike. Each second the log has the largest step and the largest step undone the next frame (back and forth:
		// a shake; smooth motion gives about none).
		void WatchPipBoy()
		{
			auto&      pz = S().pose;
			const auto fb = pz.pipBone;
			const auto fore = pz.bones[Rider::kLFore3];
			const auto hand = pz.bones[Rider::kLHand];
			const auto ref = CrateRef();
			const auto bikeRoot = ref ? ref->Get3D() : nullptr;
			if (!fb || !fore || !hand || !bikeRoot) {
				pz.pipFrames = 0;
				return;
			}
			RE::NiAVObject* model = nullptr;
			if (const auto node = fb->node ? fb->node->IsNode() : nullptr) {
				auto& kids = node->children;
				for (decltype(kids.capacity()) i = 0; i < kids.capacity() && !model; ++i) {
					model = kids[i].get();
				}
			}
			if (model != pz.pipModel) {
				pz.pipModel = model;
				REX::INFO("Pip-Boy (reads only): its bone {} a node of its own; {}", fb->node ? "has" : "has no",
					model ? std::format("the model under it is '{}'", model->name.c_str()) : std::string("no model under it"));
			}
			static constexpr Vec3 kScreen{ 6.76f, 2.40f, -4.69f };  // the middle of the screen in the model (PipboyLowPlayer.nif's Screen node)
			const auto at = [](const Rider::Xf& a_x, const Vec3& a_p) { return a_x.t + a_x.R * (a_p * a_x.s); };
			const auto in = [](const Rider::Xf& a_f, const Vec3& a_w) { return a_f.R.Transposed() * (a_w - a_f.t) / (a_f.s != 0.0f ? a_f.s : 1.0f); };
			const Rider::Xf foreW = ToXf(fore->world);
			const Vec3      byBone = at(ToXf(fb->node ? fb->node->world : fb->world), kScreen);
			const Vec3      byModel = model ? at(ToXf(model->world), kScreen) : byBone;
			const Vec3      p[4]{ in(foreW, byModel), in(foreW, byBone), in(ToXf(hand->world), byModel), in(ToXf(bikeRoot->world), byModel) };
			for (int k = 0; k < 4; ++k) {
				if (pz.pipFrames >= 1) {
					pz.pipStep[k] = std::max(pz.pipStep[k], (p[k] - pz.pipPrev[k][0]).Length());
				}
				if (pz.pipFrames >= 2) {
					pz.pipBack[k] = std::max(pz.pipBack[k], (p[k] - pz.pipPrev[k][0] * 2.0f + pz.pipPrev[k][1]).Length());
				}
				pz.pipPrev[k][1] = pz.pipPrev[k][0];
				pz.pipPrev[k][0] = p[k];
			}
			pz.pipFrames = std::min(pz.pipFrames + 1, 2);
			++pz.pipSeen;
		}

		// at the start of the next frame's player update, before anything moves: how far what was drawn is from where the
		// last pose pass put it on the bike. One frame of travel up to build 20; about 0 from build 21.
		void MeasureDrawn()
		{
			auto&      s = S();
			auto&      pz = s.pose;
			const auto player = Player();
			if (!s.riding || !pz.haveOnBike || !player || player->Get3D(false) != pz.actorRoot) {
				pz.pipFrames = 0;
				return;
			}
			WatchPipBoy();
			std::array<Vec3, 7> now;
			std::array<bool, 7> have{};
			if (!PointsOnBike(now, have)) {
				return;
			}
			const auto gap = [&](int a_k) { return have[a_k] && pz.onBikeHave[a_k] ? (now[a_k] - pz.onBike[a_k]).Length() : 0.0f; };
			pz.drawnGap[0] = std::max(pz.drawnGap[0], gap(0));
			pz.drawnGap[1] = std::max({ pz.drawnGap[1], gap(1), gap(2) });
			pz.drawnGap[2] = std::max({ pz.drawnGap[2], gap(3), gap(4) });
			pz.drawnGap[3] = std::max({ pz.drawnGap[3], gap(5), gap(6) });
			// and how far the grips are from where they were when the hands were last solved (steering moves them too)
			if (pz.haveGrip) {
				const auto      bikeRoot = CrateRef()->Get3D();
				const bool      split = s.parts.found && s.parts.root == bikeRoot;
				const Rider::Xf forkNow = split ? ToXf(s.parts.fork->world) : ToXf(bikeRoot->world);
				for (int side = 0; side < 2; ++side) {
					const Vec3 l = pz.solveFork.R.Transposed() * (pz.solveGrip[side] - pz.solveFork.t);
					pz.barGap = std::max(pz.barGap, (forkNow.t + forkNow.R * l - pz.solveGrip[side]).Length());
				}
			}
		}

		// the third-person camera looks at the skeleton's camera bones (standing eye height above the actor's
		// position, which is on the seat): bring them down to PivotHeightM above the ground under the bike
		void LowerCameraBones(bool a_on)
		{
			auto&       s = S();
			auto&       pz = s.pose;
			const auto& cfg = Cfg();
			const auto  ref = CrateRef();
			const auto  bike3D = ref ? ref->Get3D() : nullptr;
			const bool  on = cfg.camEnabled && cfg.camLowerBones && bike3D && a_on;
			for (int k = 0; k < 2; ++k) {
				const auto b = pz.camBones[k];
				if (!b || !b->parent) {
					continue;
				}
				float& lz = b->local.translate.z;
				if (!pz.camWritten[k] || lz != pz.camWrittenZ[k]) {
					pz.camAnimZ[k] = lz;  // the game's own value
				}
				if (!on) {
					if (pz.camWritten[k]) {
						b->world.translate.z += pz.camAnimZ[k] - lz;
						lz = pz.camAnimZ[k];
						pz.camWritten[k] = false;
					}
					continue;
				}
				const float animWorldZ = b->parent->world.translate.z + pz.camAnimZ[k] * b->parent->world.scale;
				const float want = bike3D->world.translate.z + cfg.camPivotHeightM * kUnitsPerMetre;
				const float delta = want - animWorldZ;
				const float newZ = pz.camAnimZ[k] + delta / std::max(b->parent->world.scale, 0.01f);
				b->world.translate.z += newZ - lz;
				lz = newZ;
				pz.camWrittenZ[k] = newZ;
				pz.camWritten[k] = true;
				if (k == 1 || !pz.camBones[1]) {
					pz.camDelta = delta;
				}
			}
		}

		// one damped spring step: x'' = w^2 (target - x) - 2 z w x'
		void Spring(float& a_x, float& a_v, float a_target, float a_hz, float a_damp, float a_dt)
		{
			const float w = 6.2831853f * std::max(a_hz, 0.05f);
			a_v += (w * w * (a_target - a_x) - 2.0f * a_damp * w * a_v) * a_dt;
			a_x += a_v * a_dt;
		}

		// upper body reacting to the ride: leans back when accelerating / forward when braking, bobs with bumps,
		// follows the bike's roll a little late
		void UpdateMotion(float a_dt)
		{
			auto&       s = S();
			auto&       pz = s.pose;
			const auto& cfg = Cfg();
			const Vec3  Z{ 0, 0, 1 };
			const Mat3  B = BodyRotation(s.vehicle.RenderRotation());
			const Vec3  up = B.Col(2).Normalized();
			Vec3        fH = B.Col(1);
			fH.z = 0.0f;
			fH = fH.Length() > 1e-3f ? fH.Normalized() : Vec3{ 0, 1, 0 };
			const Vec3  rH = VMath::Cross(fH, Z);
			Vec3        target = up + (Z - up) * cfg.poseUpright;
			target = target.Normalized();
			const float rollT = std::atan2(VMath::Dot(target, rH), VMath::Dot(target, Z));
			pz.rollPitch = VMath::Dot(target, fH);
			{
				float want = s.riding ? std::clamp(s.vehicle.YawRateDeg() * cfg.headTurnPerYawRate, -cfg.maxHeadTurnDeg, cfg.maxHeadTurnDeg) : 0.0f;
				// at walking pace there's little turning speed to go by: then as far as her body follows the handlebars
				if (const float bars = s.riding ? s.parts.steer * 57.29578f * Rider::Steering{}.headYaw : 0.0f; std::fabs(bars) > std::fabs(want)) {
					want = bars;
				}
				// build 77: rolling backwards she looks back over a shoulder, the upper body turned a little with it (Rider::LookBack)
				const float barsDeg = s.parts.steer * 57.29578f;
				const float back = -VMath::Dot(s.vehicle.Velocity(), B.Col(1));
				if (pz.lookBack.Update(s.riding && cfg.reverseHeadTurnDeg > 0.0f, back, barsDeg)) {
					const int side = pz.lookBack.side;
					REX::INFO("rider pose: {} ({:.1f} km/h {}, bars {:+.0f} deg)", side ? (side > 0 ? "looking back over her left shoulder" : "looking back over her right shoulder") : "looking ahead again",
						std::fabs(back) * 3.6f, back >= 0.0f ? "backwards" : "forwards", barsDeg);
				}
				float torso = 0.0f;
				if (pz.lookBack.side != 0) {
					want = static_cast<float>(pz.lookBack.side) * cfg.reverseHeadTurnDeg;
					torso = static_cast<float>(pz.lookBack.side) * cfg.reverseTorsoTurnDeg;
				}
				const float k = 1.0f - std::exp(-cfg.headTurnRate * std::min(a_dt, 0.1f));
				pz.headYaw += (want - pz.headYaw) * k;
				pz.torsoYaw += (torso - pz.torsoYaw) * k;
			}

			const Vec3  vel = s.vehicle.Velocity();
			const float fwdSpeed = VMath::Dot(vel, B.Col(1));
			if (!s.riding || !pz.motionInit || a_dt <= 0.0f) {
				pz.motionInit = s.riding;
				pz.prevFwdSpeed = fwdSpeed;
				pz.prevVz = vel.z;
				pz.accel = pz.accelZ = 0.0f;
				pz.lean = pz.leanV = pz.lift = pz.liftV = pz.rollV = pz.speedLean = pz.along = 0.0f;
				pz.roll = rollT;
				return;
			}
			const float dt = std::min(a_dt, 0.05f);
			pz.along = std::max(0.0f, pz.along - dt / Rider::kAlongBackSec);  // build 205: back up, unless her hands need it
			const float k = 1.0f - std::exp(-12.0f * dt);  // light smoothing of the differentiated speeds
			pz.accel += ((fwdSpeed - pz.prevFwdSpeed) / dt - pz.accel) * k;
			pz.accelZ += ((vel.z - pz.prevVz) / dt - pz.accelZ) * k;
			pz.prevFwdSpeed = fwdSpeed;
			pz.prevVz = vel.z;

			const float leanT = std::clamp((-cfg.accelLeanDegPerG * pz.accel + cfg.bumpPitchDegPerG * pz.accelZ) / 9.81f, -cfg.maxAccelLeanDeg, cfg.maxAccelLeanDeg);
			Spring(pz.lean, pz.leanV, leanT, cfg.torsoFreqHz, cfg.torsoDamping, dt);
			pz.lean = std::clamp(pz.lean, -cfg.maxAccelLeanDeg * 1.5f, cfg.maxAccelLeanDeg * 1.5f);

			// the body is pushed down when the bike accelerates up (and floats when it drops)
			const float wB = 6.2831853f * std::max(cfg.bounceFreqHz, 0.05f);
			pz.liftV += (-wB * wB * pz.lift - 2.0f * cfg.bounceDamping * wB * pz.liftV - cfg.bounceGain * pz.accelZ) * dt;
			pz.lift += pz.liftV * dt;
			const float maxLift = cfg.maxBounceUnits / kUnitsPerMetre;
			if (std::fabs(pz.lift) > maxLift) {
				pz.lift = std::clamp(pz.lift, -maxLift, maxLift);
				pz.liftV = 0.0f;
			}

			Spring(pz.roll, pz.rollV, rollT, cfg.leanLagFreqHz, cfg.leanLagDamping, dt);
			{
				const float want = cfg.speedLeanDeg * std::clamp(std::fabs(fwdSpeed) * 3.6f / std::max(cfg.speedLeanFullKmh, 1.0f), 0.0f, 1.0f);
				pz.speedLean += (want - pz.speedLean) * (1.0f - std::exp(-2.0f * dt));
			}
			pz.maxLean = std::max(pz.maxLean, std::fabs(pz.lean));
			pz.maxLift = std::max(pz.maxLift, std::fabs(pz.lift));
		}

		// She's off the bike: her bones go back to what the game's animation last had there (build 54). The next animation update writes
		// them anyway, but one it doesn't touch would stay as it was on the bike.
		void GiveBonesBack()
		{
			auto& pz = S().pose;
			if (const auto player = Player(); player && pz.ok && player->Get3D(false) == pz.actorRoot) {  // a new body has nothing of ours
				for (int i = 0; pz.haveWritten && i < Rider::kBoneCount; ++i) {
					if (const auto local = PoseLocal(i); local && SameTransform(*local, pz.written[i])) {
						*local = pz.anim[i];
					}
				}
				LowerCameraBones(false);
			}
			pz.havePose = pz.haveWritten = false;
			pz.camWritten[0] = pz.camWritten[1] = false;
		}

		void UpdatePose(float a_dt, double a_now)
		{
			auto&       s = S();
			auto&       pz = s.pose;
			const auto& cfg = Cfg();
			UpdateMotion(a_dt);
			if (!s.riding && (pz.havePose || pz.camWritten[0] || pz.camWritten[1])) {
				GiveBonesBack();
			}
			if (s.riding && cfg.poseEnabled && a_now - pz.lastLog >= 1.0) {
				pz.lastLog = a_now;
				REX::INFO("rider pose: solved {}, written after-anim/after-bike {}/{}, animation had rewritten the bones at {}/{}, skipped off main thread {}/{}, actor root off its position by up to {:.1f} units, hands short {:.1f}/{:.1f} feet short {:.1f}/{:.1f} units, finger curl {} (finger-to-hand gap L/R {:.1f}/{:.1f} units)",
					pz.solved, pz.applied[0], pz.applied[3], pz.overwritten[0], pz.overwritten[3],
					pz.offThread[0], pz.offThread[3], pz.rootGap, pz.armShort[0], pz.armShort[1], pz.legShort[0], pz.legShort[1],
					pz.fingers ? (cfg.poseEnabled ? "applied (bone tree)" : "off") : "OFF (finger bones not found)", pz.fingerGap[0], pz.fingerGap[1]);
				pz.fingerGap[0] = pz.fingerGap[1] = 0.0f;
				pz.solved = 0;
				for (int k = 0; k < 4; ++k) {
					pz.applied[k] = pz.overwritten[k] = pz.offThread[k] = 0;
				}
				REX::INFO("rider pose: frame order {} (F = bike placed, 0 after-anim, 3 after bike and seat); DRAWN against where she was posed on the bike, at most: hips {:.2f}, hands {:.2f}, feet {:.2f}, index fingertips {:.2f} units; grips moved up to {:.2f} units after the hands were solved",
					pz.lastSeq, pz.drawnGap[0], pz.drawnGap[1], pz.drawnGap[2], pz.drawnGap[3], pz.barGap);
				for (auto& g : pz.drawnGap) {
					g = 0.0f;
				}
				if (pz.pipSeen > 0) {
					REX::INFO("Pip-Boy (reads only): the middle of its screen from one drawn frame to the next, at most (and back and forth): on her forearm {:.3f} ({:.3f}) units, where its bone alone puts it {:.3f} ({:.3f}); against her hand {:.3f} ({:.3f}); against the bike {:.3f} ({:.3f}); {} frames",
						pz.pipStep[0], pz.pipBack[0], pz.pipStep[1], pz.pipBack[1], pz.pipStep[2], pz.pipBack[2], pz.pipStep[3], pz.pipBack[3], pz.pipSeen);
				}
				for (int k = 0; k < 4; ++k) {
					pz.pipStep[k] = pz.pipBack[k] = 0.0f;
				}
				pz.pipSeen = 0;
				pz.rootGap = 0.0f;
				pz.barGap = 0.0f;
				if (s.riding && Cfg().coreEnabled) {
					REX::INFO("fusion core: {} {:.1f} % (used {:.2f} % in the last second{}){}", s.core.present ? "in," : "none,", s.core.charge,
						s.core.used, BikeWear::PreWar(BikeLook::kEngine) ? ", pre-war engine: two thirds" : "", s.core.hers == 1.0f ? "" : std::format(", her perks: x {:.2f}", s.core.hers), Inserting() ? ", being put in" : "");
					s.core.used = 0.0f;
				}
				if (auto& m = s.smoke; m.found && m.frames && m.level > 0) {
					REX::INFO("smoke: on in {} of {} frames{}", m.onFrames, m.frames, m.byGame ? std::format(", the game had switched the smoke points {} times", m.byGame) : "");
					m.frames = m.onFrames = 0;
				}
				if (auto& d = s.dust; d.found && d.frames) {
					REX::INFO("tyre dust: ground {} ({}, layer {}), shown rear/front/trail/bits {}/{}/{}/{}, big clouds {}, slide {} of {} frames, activations {}, weapons holstered {}",
						d.soft ? "loose" : "hard", MaterialName(d.material), d.layer, d.onFrames[0], d.onFrames[1], d.onFrames[2], d.onFrames[3], d.moreFrames[0], d.moreFrames[1], d.frames, s.activations, s.holstered);
					d.frames = d.moreFrames[0] = d.moreFrames[1] = 0;
					for (auto& f : d.onFrames) {
						f = 0;
					}
				}
				pz.armShort[0] = pz.armShort[1] = pz.legShort[0] = pz.legShort[1] = 0.0f;
				REX::INFO("camera bones lowered {:.0f} cm", -pz.camDelta / kUnitsPerMetre * 100.0f);
				REX::INFO("rider motion: lean {:+.1f} deg (max {:.1f}), bounce {:+.1f} cm (max {:.1f}), upper body roll {:+.1f} deg, with the bike for her hands up to {:.0f} %, accel {:+.1f} m/s2",
					pz.lean, pz.maxLean, pz.lift * 100.0f, pz.maxLift * 100.0f, pz.roll * 57.29578f, pz.maxAlong * 100.0f, pz.accel);
				pz.maxLean = pz.maxLift = pz.maxAlong = 0.0f;
			}
		}

		// ------------------------------------------------------------------ a foot on the ground at a stop (build 160, FootDown.h)

		// where the front of that foot goes (0 left, 1 right): ahead of her hip and clear of the bike's side (m; at the height of the body's middle), and the way out to it
		Vec3 StandSpot(int a_side, Vec3& a_out)
		{
			const auto& v = S().vehicle;
			const Mat3  R = BodyRotation(v.BalancedRotation());
			a_out = Vec3{ R.Col(0).x, R.Col(0).y, 0.0f }.Normalized() * (a_side == 0 ? -1.0f : 1.0f);
			return v.BalancedPosition() + R.Col(1) * ((FootDown::kAhead - Cfg().pelvisModel[1]) / kUnitsPerMetre) + a_out * (FootDown::kOut / kUnitsPerMetre);
		}

		// what is there: the ground, seen from above, and whether anything solid stands between it and the bike
		void LookAtSpot(int a_side, FootDown::Spot& a_spot)
		{
			auto&       s = S();
			Vec3        out;
			const Vec3  at = StandSpot(a_side, out);
			const float wheels = at.z - s.vehicle.StandingHeight();
			const auto  ground = CastRay({ at.x, at.y, wheels + 0.6f }, { at.x, at.y, wheels - 0.4f });
			a_spot = {};
			if (ground.hit.hit) {
				Vec3 from = at - out * (FootDown::kOut / kUnitsPerMetre);
				Vec3 to = at + out * 0.1f;
				from.z = to.z = wheels + 0.35f;
				a_spot.seen = !CastRayLayer(from, to, s.rayLayer, kAllButWater).hit.hit;
				a_spot.high = ground.hit.point.z - wheels;
				a_spot.normal = ground.hit.normal.Length() > 0.5f ? ground.hit.normal.Normalized() : Vec3{ 0, 0, 1 };
			}
			s.stand.saw[a_side] = a_spot;
		}

		// ------------------------------------------------------------------ parked on its side stand (build 234, SideStand.h)

		// the ground where its sole goes, as the bike sees it standing upright there
		SideStand::Ground LookUnderStand()
		{
			const auto bike = BalancedBike();
			const auto at = [&](float a_z) { return Apply(bike, { SideStand::kSpotX, SideStand::kSpotY, a_z }) / kUnitsPerMetre; };
			const auto ground = CastRay(at(30.0f), at(-22.0f));
			if (!ground.hit.hit) {
				return {};
			}
			const Mat3 back = bike.R.Transposed();
			const Vec3 up = ground.hit.normal.Length() > 0.5f ? ground.hit.normal.Normalized() : Vec3{ 0, 0, 1 };
			const Vec3 n = back * up;
			return { true, (back * (ground.hit.point * kUnitsPerMetre - bike.t)).z, n.z > 0.2f ? -n.x / n.z : 0.0f, up.z };
		}

		// each frame: whether it stands on it, goes onto it or comes off it
		void UpdateSideStand(float a_dt)
		{
			auto&       s = S();
			auto&       p = s.parked;
			const auto  ref = CrateRef();
			const auto  root = ref ? ref->Get3D() : nullptr;
			const auto& v = s.vehicle;
			const Vec3  at = v.BalancedPosition();
			const Vec3  speed = v.Velocity();
			const bool  allDown = v.WheelsInContact() >= v.NumWheels();
			SideStand::Now now;
			now.ridden = s.riding;
			now.way = GettingOnOrOff() ? s.mount.way : -1;
			now.off = GettingOff();
			now.t = s.mount.t;
			now.still = !s.awake || v.IsResting();
			now.touches = !s.awake || (allDown && std::fabs(speed.z) < 0.1f);
			now.moves = s.awake && (std::hypot(speed.x, speed.y) > 0.25f || v.WheelsInContact() == 0);
			now.placed = !s.riding && (!p.known || (at - p.at).Length() > 0.5f + 2.0f * speed.Length() * a_dt);
			now.wait = s.repair.on;
			now.hasStand = root && Cfg().animateParts && (s.parts.root != root || (s.parts.found && s.parts.stand));  // (a new model is looked through right after this)
			p.at = at;
			p.known = true;
			SideStand::Ground ground;
			p.stand.Update(now, a_dt, [&] { return ground = LookUnderStand(); });
			if (p.stand.looks && !p.stand.told && (p.stand.stands.ok || ground.seen)) {
				p.stand.told = true;
				const auto& on = p.stand.stands;
				REX::INFO("side stand: {}; the ground there {:+.0f} cm against the wheels', rising {:.0f} % to the left", on.ok ? std::format("the bike leans {:.1f} deg on it, {:.1f} deg out{}{}", on.leanDeg, on.splayDeg,
					on.over == 0.0f ? "" : std::format(", its foot {:.1f} cm {} the ground", std::fabs(on.over) / kUnitsPerMetre * 100.0f, on.over > 0.0f ? "over" : "in"),
					s.riding ? ", as she gets off" : p.stand.Parked() ? ", at once" : "") : "no place for it here, the bike stands upright", ground.high / kUnitsPerMetre * 100.0f, ground.slope * 100.0f);
			}
		}

		// each frame after the bike's step and before it's drawn: the foot down or up, and the bike's tilt with it
		void UpdateStand(float a_dt, double a_now, const Moto::DriveInput& a_input, int a_steps)
		{
			auto&       s = S();
			auto&       f = s.stand;
			const float tilt = Cfg().footDownTiltDeg;
			f.stepped = s.riding && (f.stepped || a_steps > 0);
			UpdateSideStand(a_dt);
			const auto& parked = s.parked.stand;
			if (GettingOff()) {  // build 181: a foot that is down stays where it is, she stands up on it; the bike comes upright under her as she goes over into the movement
				const float foot = f.foot.Tilt(tilt);
				// build 234: ... or, already over to the left, it goes from there onto its stand
				s.vehicle.SetStandTilt(foot * (foot > 0.0f && parked.stands.ok ? 1.0f - parked.Over() : MountMove::Over(*s.mount.move, s.mount.t)) + parked.Lean());
				return;
			}
			FootDown::Now now;
			// build 179: getting on, her foot goes down as she goes over into the riding pose; not if both hands are needed for a core right after
			now.mayStand = s.riding && !Inserting() && (!GettingOnOrOff() || (s.mount.t >= s.mount.move->over && (s.core.present || !Cfg().coreEnabled)));
			now.standing = f.stepped && s.vehicle.Standing();
			const bool held = a_input.rearBrake && s.vehicle.HandBrakeOn();  // build 202: with it on, neither the gas nor the brake moves it from where it stands
			now.pulling = !(held && now.standing) && (a_input.throttle > 0.0f || (a_input.brake > 0.0f && a_input.power));
			now.pushing = now.pulling && a_input.throttle > 0.0f && a_input.brake <= 0.0f && a_input.power && !s.vehicle.HeldWithThrottle();  // build 165
			now.atOnce = a_now - s.mountedAt < 0.25;
			now.tiltDeg = tilt;
			const int   was = f.foot.side;
			const bool  wasPlanted = f.foot.planted;
			const float pushed = f.foot.pushed;
			f.foot.Update(now, a_dt, s.vehicle.SpeedMS() > 0.02f, LookAtSpot);
			s.vehicle.SetStandTilt(f.foot.Tilt(tilt) + parked.Lean());
			if (f.foot.side < 0) {
				f.have = false;
			}
			// the log: one line when it stands, one when it's back on the peg, and why neither goes down, once per stop
			const auto says = [](const FootDown::Spot& a_spot) { return !a_spot.seen ? std::string("no room or no ground") : std::format("{:+.0f} cm", a_spot.high * 100.0f); };
			if (was < 0 && f.foot.side >= 0) {
				f.since = a_now;
			}
			if (f.foot.planted && !wasPlanted) {
				Vec3 out;
				f.spot = StandSpot(f.foot.side, out);
				f.spot.z += f.foot.high - s.vehicle.StandingHeight();
				REX::INFO("foot: her {} foot is on the ground ({} against the wheels'), the bike {:.1f} deg over, after {:.2f} s{}", f.foot.side == 0 ? "left" : "right",
					says(f.saw[f.foot.side]), tilt, a_now - f.since, f.foot.side == 1 ? std::format("; left wouldn't do: {}", says(f.saw[0])) : "");
			} else if (wasPlanted && f.foot.swing >= 0.0f) {
				Vec3       out;
				const Vec3 gone = StandSpot(was, out) - f.spot;
				REX::INFO("foot: off the ground{}, the bike {:.0f} cm on, {:.1f} km/h", pushed > 0.0f ? std::format(", pushed off for {:.2f} s", pushed) : "",
					std::hypot(gone.x, gone.y) * 100.0f, s.vehicle.SpeedMS() * 3.6f);
			} else if (was >= 0 && f.foot.side < 0) {
				REX::INFO("foot: back on the peg{}, the bike upright", s.riding ? Inserting() ? " (a core goes in)" : "" : " (she's off)");
			} else if (now.mayStand && now.standing && tilt > 0.0f && f.foot.side < 0 && f.foot.Tried() && !f.said) {
				f.said = true;
				REX::INFO("foot: both stay on the pegs: the ground left {}, right {} (from {:+.0f} to {:+.0f} cm will do)", says(f.saw[0]), says(f.saw[1]),
					FootDown::Lowest(tilt) * 100.0f, FootDown::kHighest * 100.0f);
			}
			if (!now.standing) {
				f.said = false;
			}
		}

		// and once the bike is where it's drawn: the foot's spot on the ground as the bike sees it, for the pose passes of this frame and the next
		void NoteStandSpot(RE::TESObjectREFR* a_ref)
		{
			auto&      f = S().stand;
			const auto root = a_ref->Get3D();
			if (f.foot.side < 0 || !root) {
				return;
			}
			Vec3       out;
			Vec3       at = StandSpot(f.foot.side, out);
			const auto bike = ToXf(root->world);
			at.z += f.foot.high - S().vehicle.StandingHeight();
			if (f.foot.planted) {
				at = f.spot;  // build 165: it stands there, the bike may go
			}
			f.at = bike.R.Transposed() * (at * kUnitsPerMetre - bike.t) / (bike.s != 0.0f ? bike.s : 1.0f);
			f.up = bike.R.Transposed() * f.foot.normal;
			f.have = true;
		}

		// ------------------------------------------------------------------ engine and tyre sounds
		// Build 30: Arli's recordings, as sound records in Roadworthy.esp, played by the game like its own. The engine is one
		// loop whose playback rate and loudness follow the speed and the throttle. The tyre sounds follow the physics: a
		// skid is braking (or driving) harder than the tyres can hold, or sliding sideways. They're one-shots; a longer skid
		// carries on into the next one (the game picks one of three).

		void StopEngineSound(bool a_fade)
		{
			auto& s = S();
			if (s.sndActive) {
				if (a_fade) {
					s.snd.FadeOutAndRelease(300);
				} else {
					s.snd.Stop();
				}
			}
			s.sndActive = false;
			s.sndSpinDown = -1.0f;
			s.sndFollow = nullptr;
			s.sndLetGoAt = s.sndCheckAt = 0.0;
			s.sndFree = false;
			s.sndLanding = 0.0f;
		}

		void StopTyreSound(std::uint16_t a_fadeMs)
		{
			auto& t = S().tyre;
			if (t.playing) {
				if (a_fadeMs) {
					t.h.FadeOutAndRelease(a_fadeMs);
				} else {
					t.h.Stop();
				}
			}
			t.playing = t.skid = false;
		}

		// The engine's pitch with the rear tyre on the ground (build 30's rule, out of UpdateSound since build 118): it turns with the
		// rear wheel, so the speed decides most of it and the throttle the rest ([Sound] PitchFromThrottle); held on the brake it
		// only follows the throttle. Build 190: it goes over from one to the other as the bike is braked with the throttle open, the
		// rear tyre spinning more and more, so the revs don't sink and jump. a_load: how hard it works, 0 idling .. 1 flat out (the loudness).
		float RoadPitch(float* a_load = nullptr)
		{
			const auto& s = S();
			const auto& cfg = Cfg();
			// build 202: with the rear wheel locked by the hand brake the clutch is pulled: the revs follow the throttle alone, as in a burnout
			const float burnout = std::max(s.vehicle.Burnout(), s.vehicle.RearLocked());  // 0 riding .. 1 held on the brake
			const float speed = std::clamp((s.vehicle.SpeedMS() + s.vehicle.WheelSpin()) * 3.6f / std::max(cfg.maxSpeedKmh, 1.0f), 0.0f, 1.0f);
			const float share = std::lerp(std::clamp(cfg.soundPitchThrottle, 0.0f, 1.0f), 1.0f, burnout);
			if (a_load) {
				*a_load = std::lerp(std::clamp(0.4f * speed + 0.6f * s.lastThrottle, 0.0f, 1.0f), std::clamp(s.lastThrottle, 0.0f, 1.0f), burnout);
			}
			return cfg.soundPitchIdle + (cfg.soundPitchMax - cfg.soundPitchIdle) * std::clamp((1.0f - share) * speed + share * s.lastThrottle, 0.0f, 1.0f);
		}

		void UpdateTyreSound(float a_dt, RE::NiAVObject* a_bike)
		{
			auto&           s = S();
			auto&           t = s.tyre;
			const auto&     cfg = Cfg();
			constexpr float kNextSec = 1.2f;   // the loud part of the shortest file ends at 1.4 s
			constexpr float kLongest = 2.6f;   // all of them have ended by themselves
			constexpr float kHoldSec = 0.15f;  // a wheel skipping over a bump doesn't end a skid
			if (!cfg.tyreSoundEnabled || t.failed) {
				StopTyreSound(200);
				return;
			}
			const bool  dirt = s.dust.soft;
			const float kmh = s.vehicle.SpeedMS() * 3.6f;
			const float slide = s.vehicle.SideSlide(), demand = s.vehicle.LongDemand();

			float skid = 0.0f;
			const float spin = s.riding && s.vehicle.WheelsInContact() > 0 ? s.vehicle.WheelSpin() : 0.0f;
			if (spin > (t.skid ? 0.8f : 2.0f)) {
				skid = std::clamp(spin / 10.0f, 0.3f, 1.0f);  // the rear tyre spins
			}
			if (s.riding && s.vehicle.WheelsInContact() > 0 && kmh > (t.skid ? cfg.tyreMinKmh * 0.4f : cfg.tyreMinKmh)) {
				if (demand >= 1.0f) {
					skid = std::max(skid, std::clamp(kmh / 40.0f, 0.3f, 1.0f));
				}
				if (slide > (t.skid ? std::min(1.0f, cfg.tyreSlideMS) : cfg.tyreSlideMS)) {
					skid = std::max(skid, std::clamp(slide / 4.0f, 0.3f, 1.0f));
				}
			}
			t.off = skid > 0.0f ? 0.0f : t.off + a_dt;
			const bool skidding = skid > 0.0f || (t.skid && t.off < kHoldSec);

			float land = 0.0f, chirp = 0.0f, chirpGap = 0.0f;
			if (const float air = s.vehicle.AirborneSeconds(); air > 0.0f) {
				t.air = air;
				t.fall = -s.vehicle.Velocity().z;
			} else {
				if (t.air > 0.3f && dirt && s.riding) {
					land = std::clamp(t.fall / 4.0f, 0.3f, 1.0f);
				}
				// Build 118: the engine revved freely in the air (UpdateSound, still marked free in this frame, its first on the
				// ground): if its revs are off the road's, the rear tyre is pulled to the ground's speed as it lands, with a chirp
				// (the squeal's start, faded out after [Sound] LandingChirpSec; on dirt the dirt sound). Revs up (the throttle
				// held) and down (closed) both chirp.
				if (cfg.landingChirp && s.riding && s.sndActive && s.sndFree) {
					chirpGap = std::fabs(s.sndPitch - RoadPitch()) / std::max(cfg.soundPitchMax - cfg.soundPitchIdle, 0.01f);
					if (chirpGap >= cfg.landingChirpMinGap) {
						chirp = std::clamp(chirpGap / 0.5f, 0.3f, 1.0f);
					}
				}
				t.air = 0.0f;
			}
			const bool chirpOnly = chirp > land;  // a landing that would be silent, or quieter, without the chirp: short
			land = std::max(land, chirp);

			t.age += a_dt;
			if (t.playing && t.age > kLongest) {
				t.playing = t.skid = false;
			}
			if (t.playing && t.chirp && !t.skid && t.age > cfg.landingChirpSec) {
				StopTyreSound(120);  // build 118: the chirp's end
			}
			const bool landNow = land > 0.0f && (!t.playing || t.age > 0.5f);
			// a skid that's nearly over (below the starting speed) plays out on the sound it has
			const bool skidNow = skid > 0.0f && (kmh > cfg.tyreMinKmh || spin > 2.0f) && (!t.playing || dirt != t.dirt || t.age > kNextSec);
			if (landNow || skidNow) {
				const auto dh = RE::TESDataHandler::GetSingleton();
				const auto form = dh ? dh->LookupForm<RE::BGSSoundDescriptorForm>(dirt ? cfg.tyreDirtID : cfg.tyreSquealID, cfg.soundPlugin) : nullptr;
				const auto am = RE::BSAudioManager::GetSingleton();
				if (!form || !am) {
					t.failed = true;
					REX::WARN("tyre sound: descriptor {:X} in {} not found (or no audio manager); no tyre sounds", dirt ? cfg.tyreDirtID : cfg.tyreSquealID, cfg.soundPlugin);
					return;
				}
				StopTyreSound(250);
				t.h = RE::BSSoundHandle{};
				const bool got = am->GetSoundHandle(t.h, static_cast<RE::BSISoundDescriptor*>(form), 0.0f, static_cast<std::uint32_t>(cfg.soundFlags));
				t.h.SetObjectToFollow(a_bike);
				t.playing = true;
				t.skid = skidding;
				t.chirp = landNow && chirpOnly && !skidNow;
				t.dirt = dirt;
				t.age = 0.0f;
				t.level = std::max(skid, land);
				t.sentAtt = (dirt ? cfg.tyreDirtAttenuation : cfg.tyreSquealAttenuation) + static_cast<int>(1000.0f * (1.0f - t.level));
				t.h.SetStaticAttenuation(static_cast<std::uint16_t>(std::clamp(t.sentAtt, 0, 10000)));
				const bool played = t.h.Play();
				REX::INFO("tyre sound: {} ({}) on {}: {:.0f} km/h, brake/drive {:.2f} of grip, sliding {:.1f} m/s, rear tyre spinning {:.1f} m/s, fell at {:.1f} m/s{}; loudness {:.2f}, handle {}, play {}",
					dirt ? "dirt" : "squeal", landNow ? (t.chirp ? "landing chirp" : "landing") : "skid", MaterialName(s.dust.material), kmh, demand, slide, spin,
					landNow ? t.fall : 0.0f,
					landNow && chirp > 0.0f ? std::format(", the engine's revs {:.2f} of their range off the road's", chirpGap) : std::string(), t.level,
					got ? "ok" : "FAILED", played);
				return;
			}
			if (!t.playing) {
				return;
			}
			if (skidding) {
				t.skid = true;
				if (skid > 0.0f) {
					t.level += (skid - t.level) * (1.0f - std::exp(-6.0f * a_dt));
				}
				const int att = std::clamp((t.dirt ? cfg.tyreDirtAttenuation : cfg.tyreSquealAttenuation) + static_cast<int>(1000.0f * (1.0f - t.level)), 0, 10000);
				if (std::abs(att - t.sentAtt) >= 50) {
					t.sentAtt = att;
					t.h.SetStaticAttenuation(static_cast<std::uint16_t>(att));
				}
			} else if (t.skid) {
				StopTyreSound(250);  // the tyres grip again
			}
		}

		// ------------------------------------------------------------------ the sound of riding through water (build 141)
		// Two of the game's steady recordings, as sound records of our own with the engine's settings (make_esp.py), both running while she
		// rides through water; how loud each is and how fast they play is in WaterSplash.h (BedAt). They start at the water's edge and end
		// after a second of silence (out of it, or standing in it).
		void StopWaterSound(std::uint16_t a_fadeMs, const char* a_why)
		{
			auto& w = S().waterSound;
			if (w.active) {
				for (auto& h : w.h) {
					if (a_fadeMs) {
						h.FadeOutAndRelease(a_fadeMs);
					} else {
						h.Stop();
					}
				}
				REX::INFO("water sound: ended after {:.1f} s ({})", w.played, a_why);
			}
			w.active = false;
			w.follow = nullptr;
			w.silent = w.played = 0.0f;
		}

		void UpdateWaterSound(float a_dt, RE::NiAVObject* a_bike)
		{
			auto&       s = S();
			auto&       w = s.waterSound;
			const auto& cfg = Cfg();
			if (!cfg.waterSound || w.failed) {
				StopWaterSound(0, "switched off");
				return;
			}
			Vec3               at[2];
			WaterSplash::Wheel wheels[2];
			if (s.awake) {  // asleep, the speed is the one it had when it was parked: as if out of the water
				WheelsInWater(at, wheels);
			}
			const auto bed = w.hearing.Step(wheels, a_dt);
			const int  want[2]{ bed.stream, bed.churn };
			const bool heard = want[0] < WaterSplash::kSilent || want[1] < WaterSplash::kSilent;
			if (w.active && w.follow != a_bike) {
				if (w.follow) {
					StopWaterSound(0, "the bike's model changed under it");  // the game stopped it with the old model; started again below
				} else {  // let go of before the plugin re-made the bike: the same sound goes on
					for (auto& h : w.h) {
						h.SetObjectToFollow(a_bike);
					}
					w.follow = a_bike;
				}
			}
			const auto attenuation = [&](int a_i) { return want[a_i] >= WaterSplash::kSilent ? WaterSplash::kSilent : std::clamp(want[a_i] + cfg.waterSoundAttenuation, 0, WaterSplash::kSilent); };
			if (!w.active) {
				if (!heard) {
					return;
				}
				const auto dh = RE::TESDataHandler::GetSingleton();
				const auto am = RE::BSAudioManager::GetSingleton();
				RE::BGSSoundDescriptorForm* forms[2]{};
				for (int i = 0; i < 2; ++i) {
					forms[i] = dh ? dh->LookupForm<RE::BGSSoundDescriptorForm>(0x825 + i, cfg.soundPlugin) : nullptr;  // MC_WaterStreamLP, MC_WaterChurnLP
				}
				if (!forms[0] || !forms[1] || !am) {
					w.failed = true;
					REX::WARN("water sound: descriptors 825 and 826 in {} not found (or no audio manager); no water sound", cfg.soundPlugin);
					return;
				}
				bool got[2], played[2];
				for (int i = 0; i < 2; ++i) {
					w.h[i] = RE::BSSoundHandle{};
					got[i] = am->GetSoundHandle(w.h[i], static_cast<RE::BSISoundDescriptor*>(forms[i]), 0.0f, static_cast<std::uint32_t>(cfg.soundFlags));
					w.h[i].SetObjectToFollow(a_bike);
					w.sentAtt[i] = attenuation(i);
					w.h[i].SetStaticAttenuation(static_cast<std::uint16_t>(w.sentAtt[i]));
					w.h[i].SetFrequency(bed.rate);
					played[i] = w.h[i].Play();
				}
				w.sentRate = bed.rate;
				w.follow = a_bike;
				w.active = true;
				w.silent = w.played = 0.0f;
				REX::INFO("water sound: stream and churn started (ids {} and {}, handles {} {}, play {} {})", w.h[0].soundID, w.h[1].soundID, got[0] ? "ok" : "FAILED", got[1] ? "ok" : "FAILED", played[0], played[1]);
				return;
			}
			w.played += a_dt;
			w.silent = heard ? 0.0f : w.silent + a_dt;
			if (w.silent > 1.0f) {
				StopWaterSound(100, w.hearing.there > 0.0f ? "standing in the water" : "out of the water");
				return;
			}
			for (int i = 0; i < 2; ++i) {
				const int att = attenuation(i);
				if (std::abs(att - w.sentAtt[i]) >= 20 || (att != w.sentAtt[i] && att == WaterSplash::kSilent)) {
					w.sentAtt[i] = att;
					w.h[i].SetStaticAttenuation(static_cast<std::uint16_t>(att));
				}
			}
			if (std::fabs(bed.rate - w.sentRate) >= 0.005f) {  // the game keeps hundredths
				w.sentRate = bed.rate;
				for (auto& h : w.h) {
					h.SetFrequency(bed.rate);
				}
			}
		}

		// How much quieter than its file the engine is (hundredths of a dB) at a_load, 0 idling .. 1 flat out. Build 210: "Engine Sound: Loud" on the tape is
		// 4 dB more, idling and flat out (Arli: "a little bit louder"): with the ini's own numbers that is the file as loud as it is.
		int EngineAttenuation(float a_load)
		{
			constexpr int kLouder = 400;
			const auto&   cfg = Cfg();
			return std::clamp(cfg.soundAttenuation + static_cast<int>(cfg.soundIdleAttenuation * (1.0f - a_load)) - (Holotape::LoudEngine() ? kLouder : 0), 0, 10000);
		}

		// Starts the engine loop on the bike's model, at a_pitch and a_load (0 idling .. 1 flat out: the loudness). false: the sound
		// record or the audio manager is missing (no engine sound for the session). Build 115: also used when the bike is re-made
		// under a running engine, at the pitch and loudness the old one had; a_why is added to the log line.
		// Build 230: a_starts: the engine starts, not only its sound: the same loop with Arli's engine start in front of it (MC_EngineStartLPM; one file, so the
		// two can't come apart). Without that record, or with a sound of the player's own in the ini, only the loop, as up to build 229.
		bool StartEngineSound(RE::NiAVObject* a_bike3D, float a_pitch, float a_load, const std::string& a_why, bool a_starts)
		{
			auto&       s = S();
			const auto& cfg = Cfg();
			const auto  dh = RE::TESDataHandler::GetSingleton();
			const auto  start = dh && a_starts && cfg.soundFormID == Settings{}.soundFormID ? dh->LookupForm<RE::BGSSoundDescriptorForm>(0x846, cfg.soundPlugin) : nullptr;
			const auto  form = start ? start : dh ? dh->LookupForm<RE::BGSSoundDescriptorForm>(cfg.soundFormID, cfg.soundPlugin) : nullptr;
			const auto  am = RE::BSAudioManager::GetSingleton();
			if (!form || !am) {
				s.sndFailed = true;
				REX::WARN("engine sound: descriptor {:06X} in {} not found (or no audio manager); no sound", cfg.soundFormID, cfg.soundPlugin);
				return false;
			}
			s.snd = RE::BSSoundHandle{};
			const bool got = am->GetSoundHandle(s.snd, static_cast<RE::BSISoundDescriptor*>(form), 0.0f, static_cast<std::uint32_t>(cfg.soundFlags));
			s.snd.SetObjectToFollow(a_bike3D);
			s.sndFollow = a_bike3D;
			s.sndLoad = a_load;
			s.sndSentAtt = EngineAttenuation(a_load);
			s.snd.SetStaticAttenuation(static_cast<std::uint16_t>(s.sndSentAtt));
			s.sndPitch = s.sndSentPitch = a_pitch;
			s.snd.SetFrequency(s.sndPitch);
			const bool played = s.snd.Play();
			s.sndActive = true;
			s.sndSpinDown = -1.0f;
			REX::INFO("engine sound: {:08X} handle {} (id {}), play {}{}", form->GetFormID(), got ? "ok" : "FAILED", s.snd.soundID, played, a_why);
			return true;
		}

		void UpdateSound(float a_dt)
		{
			auto&       s = S();
			const auto& cfg = Cfg();
			const auto  ref = CrateRef();
			const auto  bike3D = ref ? ref->Get3D() : nullptr;
			if (!cfg.soundEnabled || !bike3D) {
				if (s.sndActive) {
					StopEngineSound(false);
				}
				StopTyreSound(0);
				StopWaterSound(0, cfg.soundEnabled ? "the bike has no model now" : "sounds off");
				return;
			}
			UpdateTyreSound(a_dt, bike3D);
			UpdateWaterSound(a_dt, bike3D);
			const bool engineOn = s.riding && EngineRunning();
			if (engineOn && !s.sndActive && !s.sndFailed && !StartEngineSound(bike3D, cfg.soundPitchIdle, 0.0f, " (the engine starts)", true)) {
				return;
			}
			if (!s.sndActive) {
				return;
			}
			if (bike3D != s.sndFollow && !s.sndFollow) {
				// Build 116: it let go of the old bike's model before the plugin removed the bike (LetSoundsGoOf), so the game
				// didn't stop it: the same sound follows the new bike's model. A look 1 s later says whether it is still playing.
				s.snd.SetObjectToFollow(bike3D);
				s.sndFollow = bike3D;
				const double now = Platform::NowSeconds();
				REX::INFO("engine sound: (id {}) follows the re-made bike, the same sound going on ({:.0f} ms after it let go of the old one; the audio manager {}, playing {})",
					s.snd.soundID, (now - s.sndLetGoAt) * 1000.0, s.snd.IsValid() ? "knows it" : "no longer knows it", s.snd.IsPlaying() ? "yes" : "no");
				s.sndLetGoAt = 0.0;
				s.sndCheckAt = now + 1.0;
			} else if (bike3D != s.sndFollow) {
				// Build 115: the bike's model changed under the sound without it letting go first (since build 116 only a change the
				// plugin didn't make: the game's own), so the game stops it as the old model goes (TEST.md build 115 Test 2). It is
				// stopped here and a new one started on the new bike, at the pitch and loudness it had; while it spins down after the
				// ride it just stops. Up to build 114 it was only pointed at the new model and still counted as playing: quiet for the
				// rest of the ride. The line says what the game made of the old one then (IsValid asks the audio manager; IsPlaying
				// too, unless the handle assumes success and answers itself).
				const bool  valid = s.snd.IsValid();
				const bool  playing = s.snd.IsPlaying();
				const bool  assumes = s.snd.assumeSuccess;
				const auto  oldID = s.snd.soundID;
				const float pitch = s.sndPitch;
				const float load = s.sndLoad;
				StopEngineSound(false);
				REX::INFO("engine sound: the bike's model changed under it (the bike re-made); the old sound (id {}): the audio manager {}, playing {} ({}); {}",
					oldID, valid ? "still knows it" : "no longer knows it", playing ? "yes" : "no", assumes ? "the handle's own answer" : "the audio manager's answer",
					engineOn ? "stopped, a new one started on the new bike" : "it was spinning down: stopped");
				if (!engineOn || !StartEngineSound(bike3D, pitch, load, std::format(" (on the re-made bike, at pitch {:.2f} and loudness {:.2f})", pitch, load), false)) {
					return;
				}
			}
			if (s.sndCheckAt > 0.0 && Platform::NowSeconds() >= s.sndCheckAt) {  // build 116 (reads only)
				s.sndCheckAt = 0.0;
				REX::INFO("engine sound: (id {}) 1 s after it was handed over to the re-made bike: the audio manager {}, playing {}", s.snd.soundID,
					s.snd.IsValid() ? "knows it" : "no longer knows it", s.snd.IsPlaying() ? "yes" : "no");
			}
			float target, load = 0.0f, rate = cfg.soundPitchRate;
			if (engineOn) {
				s.sndSpinDown = -1.0f;
				const float air = s.vehicle.AirborneSeconds();
				if (cfg.soundAirRevs && air > cfg.soundAirDelaySec) {
					// Build 118 (Arli: the engine sounded the same off a ledge or ramp): in the air no tyre holds the engine back, so
					// it follows the throttle alone, from idle (closed) to the top pitch (open), and climbs fast. Not before both
					// wheels have been off the ground [Sound] AirDelaySec, so a bump doesn't make it flutter. Sound only.
					const float throttle = std::clamp(s.lastThrottle, 0.0f, 1.0f);
					target = cfg.soundPitchIdle + (cfg.soundPitchMax - cfg.soundPitchIdle) * throttle;
					load = throttle;
					rate = target > s.sndPitch ? cfg.soundAirRiseRate : cfg.soundAirFallRate;
					s.sndFree = true;
					s.sndAir = air;
				} else {
					target = RoadPitch(&load);
					if (s.sndFree) {
						// build 118: landed: the tyre on the ground pulls the revs back to the road's, quickly
						s.sndFree = false;
						s.sndLanding = cfg.soundLandSec;
						REX::INFO("engine sound: landed after {:.2f} s in the air, throttle {:.2f}: revs at pitch {:.2f}, the road's {:.2f}; pulled back to it over {:.2f} s",
							s.sndAir, s.lastThrottle, s.sndPitch, target, cfg.soundLandSec);
					}
					if (s.sndLanding > 0.0f) {
						rate = cfg.soundLandRate;
						s.sndLanding -= a_dt;
					}
				}
			} else {
				s.sndFree = false;
				s.sndLanding = 0.0f;
				if (s.sndSpinDown < 0.0f) {
					s.sndSpinDown = 0.0f;
				}
				s.sndSpinDown += a_dt;
				target = cfg.soundPitchIdle * 0.6f;
				if (s.sndSpinDown >= cfg.soundSpinDownSec) {
					StopEngineSound(true);
					return;
				}
			}
			if (engineOn) {
				// build 144: with water in it the engine's sound slows way down, to where it goes when it's switched off; also idling
				target = WaterEngine::Pitch(s.engineWater.engine.water, target, cfg.soundPitchIdle * 0.6f);
			}
			const float follow = 1.0f - std::exp(-rate * a_dt);
			s.sndPitch += (target - s.sndPitch) * follow;
			if (std::fabs(s.sndPitch - s.sndSentPitch) >= 0.005f) {  // the game keeps hundredths
				s.sndSentPitch = s.sndPitch;
				s.snd.SetFrequency(s.sndPitch);
			}
			s.sndLoad += (load - s.sndLoad) * follow;
			// build 190, for the log: how the revs went from braking with the throttle open to the standstill
			if (const float b = s.vehicle.Burnout(); b > 0.0f && b < 1.0f && s.lastThrottle >= 0.9f) {
				if (s.rollSec <= 0.0f) {
					s.rollKmh = s.vehicle.SpeedMS() * 3.6f;
					s.rollPitch = s.rollLeast = s.sndPitch;
				}
				s.rollSec += a_dt;
				s.rollLeast = std::min(s.rollLeast, s.sndPitch);
			} else if (s.rollSec > 0.0f) {
				if (s.rollSec > 0.3f && s.rollLines < 60) {
					++s.rollLines;
					REX::INFO("braking with the throttle open: from {:.0f} km/h to {} in {:.1f} s, the rear tyre spinning {:.0f} km/h; revs at pitch {:.2f}, never under {:.2f}, now {:.2f}", s.rollKmh,
						b >= 1.0f ? std::string("a standstill") : std::format("{:.0f}", s.vehicle.SpeedMS() * 3.6f), s.rollSec, s.vehicle.WheelSpin() * 3.6f, s.rollPitch, s.rollLeast, s.sndPitch);
				}
				s.rollSec = 0.0f;
			}
			const int att = EngineAttenuation(s.sndLoad);
			if (std::abs(att - s.sndSentAtt) >= 20) {
				s.sndSentAtt = att;
				s.snd.SetStaticAttenuation(static_cast<std::uint16_t>(att));
			}
		}

		// local rotation as the engine stores it (see ApplyTransform)
		RE::NiMatrix3 StoredLocal(const Mat3& a_m) { return ToNi(Cfg().renderTranspose ? a_m.Transposed() : a_m); }

		Mat3 RotX(float a)
		{
			const float c = std::cos(a), s = std::sin(a);
			Mat3        m = Mat3::Diag(1.0f, c, c);
			m.m[1][2] = -s;
			m.m[2][1] = s;
			return m;
		}

		// spins the wheels, turns the fork and moves the wheels with their suspension (split mesh only).
		// Model frame: front is -Y, +Z up; units are game units. Called before the bike is placed for the frame.
		void AnimateParts(RE::TESObjectREFR* a_ref, const Vec3& a_pos, const Quat& a_rot)
		{
			auto&       s = S();
			auto&       p = s.parts;
			const auto& cfg = Cfg();
			const auto  root = a_ref->Get3D();
			if (!root) {
				p.root = nullptr;
				p.found = false;
				return;
			}
			if (root != p.root) {
				static const RE::BSFixedString nFork("MC_Fork"), nLower("MC_ForkLower"), nFront("MC_FrontWheel"), nRear("MC_RearWheel"), nStand("MC_Stand");
				p = {};
				p.root = root;
				p.fork = root->GetObjectByName(nFork);
				p.forkLower = root->GetObjectByName(nLower);
				p.frontWheel = root->GetObjectByName(nFront);
				p.rearWheel = root->GetObjectByName(nRear);
				p.stand = root->GetObjectByName(nStand);  // build 234 (tools\nifsplit\add_stand.py)
				p.found = p.fork && p.forkLower && p.frontWheel && p.rearWheel;
				if (p.found) {
					// Build 167: where the parts are in the mesh, taken once, from the first model of the bike in this run of the game, before anything
					// here has moved them; every model is made from the same mesh. Up to build 166 each model was asked, and one kept through a load
					// still had its wheels where the suspension had put them: they stayed that much too high or too low.
					struct RestPlaces
					{
						RE::NiPoint3 forkLower, fork, rearWheel;
					};
					static const RestPlaces rest{ p.forkLower->local.translate, p.fork->local.translate, p.rearWheel->local.translate };
					const auto off = [](const RE::NiPoint3& a_is, const RE::NiPoint3& a_rest) { return a_is.GetDistance(a_rest) / kUnitsPerMetre * 100.0f; };
					const float front = off(p.forkLower->local.translate, rest.forkLower), rear = off(p.rearWheel->local.translate, rest.rearWheel);
					if (front > 0.01f || rear > 0.01f) {
						REX::INFO("bike parts: this model was in use before (kept through a load): front wheel {:.1f} cm and rear wheel {:.1f} cm off their places in the mesh", front, rear);
					}
					p.forkLowerT = rest.forkLower;
					p.forkT = rest.fork;
					p.rearWheelT = rest.rearWheel;
				}
				REX::INFO("bike parts: {}{}", p.found ? "fork, fork slider and both wheels found (animated)" : "not found (vanilla mesh: nothing to animate)", p.stand ? ", and the side stand" : "");
			}
			if (!p.found || !cfg.animateParts) {
				return;
			}
			const float dt = std::clamp(s.lastFrameDt, 0.0f, 0.1f);
			const Mat3  R = BodyRotation(a_rot);

			// spin from the distance rolled along the bike since the last frame
			if (p.havePos) {
				const float d = VMath::Dot(a_pos - p.lastPos, R.Col(1));
				if (std::fabs(d) < 2.0f) {  // not after a reset or respawn
					const float a = cfg.spinSign * d / cfg.visualWheelRadius;
					p.spinF = std::remainder(p.spinF + a, 6.28318530718f);
					p.spinR = std::remainder(p.spinR + a * (1.0f - s.vehicle.RearLocked()) + cfg.spinSign * s.vehicle.WheelSpin() * dt / cfg.visualWheelRadius, 6.28318530718f);
				}
			}
			p.lastPos = a_pos;
			p.havePos = true;

			// suspension: where the physics puts the tyre's contact relative to the modelled tyre
			const float rake = cfg.forkRakeDeg * 0.017453293f;
			const float cosR = std::max(std::cos(rake), 0.2f);
			const float ref = cfg.height * 0.5f + cfg.restLength + cfg.wheelRadius + cfg.visualOffsetZ + (cfg.modelAxleZ - cfg.visualWheelRadius);
			const float k = 1.0f - std::exp(-cfg.suspensionVisualRate * dt);
			auto travel = [&](int a_wheel, float a_down, float a_up, float& a_off) {
				float target = 0.0f;
				if (cfg.suspensionVisual && s.vehicle.NumWheels() == 2) {
					target = std::clamp(std::max(s.vehicle.WheelCompression(a_wheel), 0.0f) - ref, -a_down, a_up);
				}
				a_off += (target - a_off) * k;
			};
			travel(0, cfg.frontTravelDownM, cfg.frontTravelUpM, p.offF);
			travel(1, cfg.rearTravelM, cfg.rearTravelM, p.offR);

			// steering: turning the bars about the raked axis by t turns the road wheel by about t * cos(rake). Build 103: the angle
			// at the moment the body is drawn (between the last two physics steps, as a_pos and a_rot), not the last step's.
			const float maxT = cfg.steerVisualMaxDeg * 0.017453293f;
			const auto& parked = s.parked.stand;  // build 234: on its stand the bars are turned to the left
			const float steer = std::lerp(std::clamp(s.vehicle.RenderSteerAngle() * cfg.steerVisualScale / cosR, -maxT, maxT), SideStand::kBarsDeg * SideStand::kRad, parked.Bars());
			const Vec3  axis{ 0.0f, std::sin(rake), std::cos(rake) };  // up the steering head, model frame
			p.steer = steer;

			p.fork->local.rotate = StoredLocal(Quat::AxisAngle(axis, steer).ToMat3());
			const float slide = p.offF / cosR * kUnitsPerMetre;
			p.forkLower->local.translate = { p.forkLowerT.x + axis.x * slide, p.forkLowerT.y + axis.y * slide, p.forkLowerT.z + axis.z * slide };
			p.frontWheel->local.rotate = StoredLocal(RotX(p.spinF));
			p.rearWheel->local.rotate = StoredLocal(RotX(p.spinR));
			p.rearWheel->local.translate = { p.rearWheelT.x, p.rearWheelT.y, p.rearWheelT.z + p.offR * kUnitsPerMetre };
			if (p.stand) {
				p.stand->local.rotate = StoredLocal(SideStand::Turn(parked.Out(), parked.stands.splayDeg));
			}
		}

		// pushes the parts' new local transforms into their world transforms (after the root is placed)
		void PropagateParts()
		{
			const auto& p = S().parts;
			if (!p.found || !Cfg().animateParts) {
				return;
			}
			for (auto node : { p.fork, p.rearWheel, p.stand }) {
				if (node && node->parent) {
					PropagateWorld(node, node->parent->world, Cfg().renderTranspose);
				}
			}
		}

		// Build 203: the big clouds and the slide's dust, src\Dust.h. Each frame the points are turned the way they throw: by the ground, whatever the bike's
		// lean, and to a side drawn anew. Returns how many the game had switched on that should be off.
		int UpdateMoreDust(float a_dt, double a_now, bool a_any, float a_kmh, float a_spinKmh)
		{
			auto&       s = S();
			auto&       d = s.dust;
			const auto& cfg = Cfg();
			const auto  show = cfg.dustClouds ? d.clouds.Update(a_dt, { a_any, d.soft, a_kmh, a_spinKmh, s.riding ? s.vehicle.RearLocked() : 0.0f, s.vehicle.TailOutDeg() }, cfg.dustCloudMinKmh) : Dust::Show{};
			const Mat3  body = BodyRotation(s.vehicle.RenderRotation());
			const Mat3  toModel = ModelRotation(body).Transposed();
			int         shownByGame = 0;
			for (int i = 0; i < 4; ++i) {
				const auto node = d.more[i];
				if (!node) {
					continue;
				}
				const bool cloud = i < 2;
				const bool on = cloud ? show.cloud[i] : show.slide[i - 2];
				if (on && node->parent) {
					const Vec3 way = Dust::Direction(body.Col(0), s.vehicle.GroundNormal(), d.clouds.Side(i), cloud);
					node->local.rotate = StoredLocal(Rider::RotationFromTo({ 0.0f, 0.0f, 1.0f }, toModel * way));  // a point throws along its own Z
					node->local.scale = (cloud ? show.cloudSize : show.slideSize) * cfg.dustCloudSize * cfg.dustScale;
					PropagateWorld(node, node->parent->world, cfg.renderTranspose);  // as the wheels: the bike was placed before this
				}
				if (on != d.moreOn[i]) {
					d.moreOn[i] = on;
					node->SetAppCulled(!on);
					if (!on) {
						node->local.scale = Dust::kHidden;
					}
				} else if (!on && !node->GetAppCulled()) {
					node->SetAppCulled(true);
					++shownByGame;
				}
			}
			const bool clouds = show.cloudSize > Dust::kHidden, slide = show.slideSize > Dust::kHidden;
			d.moreFrames[0] += clouds;
			d.moreFrames[1] += slide;

			// what it costs, for the log
			auto& c = s.dustCost;
			if (s.riding) {
				c.cost.Frame(a_dt, clouds || slide);
				if (cfg.testTools) {  // two numbers of the game's, only read (4C1810 and 16DB150)
					static REL::Relocation<float*>         share{ REL::ID(2666498) };
					static REL::Relocation<std::uint32_t*> count{ REL::ID(2703527) };
					c.share = std::min(c.share, *share);
					c.most = std::max(c.most, *count);
				}
			}
			if ((c.riding && !s.riding) || (s.riding && a_now - c.loggedAt > 60.0)) {
				if (c.loggedAt > 0.0 && c.cost.Frames(true)) {
					REX::INFO("dust cost: {:.2f} ms a frame with the bigger dust in the air ({} frames), {:.2f} without ({}); right after it begins against right before: {:+.2f} ms ({} times){}",
						c.cost.Ms(true), c.cost.Frames(true), c.cost.Ms(false), c.cost.Frames(false), c.cost.PairMs(), c.cost.Pairs(),
						cfg.testTools ? std::format("; particles in the scene: {} counted at most, every effect let out at least {:.0f} % of its own", c.most, 100.0f * c.share) : "");
				}
				c.loggedAt = a_now;
			}
			c.riding = s.riding;
			return shownByGame;
		}

		// draws the bike and places the rider from the current physics state (no camera changes in here)
		// ------------------------------------------------------------------ tyre dust
		// The split mesh carries four add-on nodes (BSValueNode -> vanilla ADDN particle effects, attached by the
		// game when the bike's 3D loads). We only show or hide them: puffs at both tyres, a trail and dirt bits
		// behind the rear one, more on dirt/grass (terrain) than on roads, none when stopped, a puff on landing.
		// The game switches every such node on when it attaches the bike's area (ID 2200841: after a load, or when the
		// player comes back) and off when it detaches it (ID 2200842). So what should be off is checked on the node
		// itself (build 36), not on what we set last.
		void UpdateDust(RE::TESObjectREFR* a_ref, float a_dt, double a_now)
		{
			auto&       s = S();
			auto&       d = s.dust;
			const auto& cfg = Cfg();
			const auto  root = a_ref->Get3D();
			if (!root) {
				d.root = nullptr;
				d.found = false;
				return;
			}
			if (root != d.root) {
				static const RE::BSFixedString names[4]{ "MC_DustRear", "MC_DustFront", "MC_DustTrail", "MC_DirtBits" };
				d = {};
				d.root = root;
				int n = 0;
				for (int i = 0; i < 4; ++i) {
					d.node[i] = root->GetObjectByName(names[i]);
					n += d.node[i] ? 1 : 0;
				}
				d.found = n > 0;
				int more = 0;
				for (int i = 0; i < 4; ++i) {
					static const RE::BSFixedString moreNames[4]{ Dust::kCloudNode[0], Dust::kCloudNode[1], Dust::kSlideNode[0], Dust::kSlideNode[1] };
					if (d.more[i] = root->GetObjectByName(moreNames[i]); d.more[i]) {
						++more;
						d.more[i]->local.scale = Dust::kHidden;
						d.more[i]->SetAppCulled(true);
					}
				}
				REX::INFO("tyre dust: {} of 4 dust nodes found in the bike mesh{}, {} of 4 of the bigger dust (build 203)", n, n ? "" : " (old mesh: no dust)", more);
				for (int i = 0; i < 4; ++i) {
					if (d.node[i]) {
						d.node[i]->SetAppCulled(true);
					}
				}
			}
			if (!d.found) {
				return;
			}
			const auto& st = s.vehicle.State();
			const float kmh = s.vehicle.Velocity().Length() * 3.6f;
			const bool  grounded = s.vehicle.WheelsInContact() > 0;
			// the ground under the bike, a few times a second
			if (a_now - d.surfaceAt > 0.25) {
				d.surfaceAt = a_now;
				const auto r = CastRay(st.pos + Vec3{ 0, 0, 0.5f }, st.pos - Vec3{ 0, 0, 2.0f }, true);
				if (r.hit.hit) {
					d.layer = r.layerHit;
					d.material = r.material;
					d.soft = LooseGround(r.material, r.layerHit);
				}
			}
			if (s.vehicle.AirborneSeconds() > 0.3f) {
				d.landing = -1.0f;  // in the air: arm the landing puff
			} else if (d.landing < 0.0f && grounded) {
				d.landing = cfg.dustLandingSec;
			} else if (d.landing > 0.0f) {
				d.landing = std::max(0.0f, d.landing - a_dt);
			}
			const bool  any = cfg.dustEnabled && grounded && s.awake && s.water.depth < 0.05f;  // asleep, the speed is the one it had when it was parked; build 139: no dust in water, whose bottom may be dirt
			const bool  landing = any && d.landing > 0.0f;
			const float minPuff = d.soft ? cfg.dustMinKmh : cfg.dustHardMinKmh;
			const float spinKmh = s.riding ? s.vehicle.WheelSpin() * 3.6f : 0.0f;
			const bool  spinning = any && (spinKmh > cfg.dustMinKmh ||  // the rear tyre digs: dirt, or smoke on hard ground
											  (s.riding && kmh > cfg.dustMinKmh && s.vehicle.RearLocked() > 0.5f));  // build 202: or slides, locked
			bool        want[4];
			want[0] = landing || spinning || (any && kmh > minPuff);                        // rear puff
			want[1] = landing || (any && d.soft && kmh > cfg.dustTrailMinKmh);              // front puff
			want[2] = (any && d.soft && kmh > cfg.dustTrailMinKmh) || (landing && d.soft);  // trail
			want[3] = any && d.soft && (spinning || kmh > cfg.dustMinKmh);                  // dirt bits
			const float scale = cfg.dustScale * std::clamp(0.6f + std::max(kmh, spinKmh) / 60.0f, 0.6f, 1.5f) * (landing ? 1.3f : 1.0f);
			++d.frames;
			int shownByGame = 0;
			for (int i = 0; i < 4; ++i) {
				if (!d.node[i]) {
					continue;
				}
				if (want[i] != d.on[i]) {
					d.on[i] = want[i];
					d.node[i]->SetAppCulled(!want[i]);
				} else if (!want[i] && !d.node[i]->GetAppCulled()) {
					d.node[i]->SetAppCulled(true);
					++shownByGame;
				}
				if (want[i]) {
					++d.onFrames[i];
					d.node[i]->local.scale = scale;
				}
			}
			shownByGame += UpdateMoreDust(a_dt, a_now, any, kmh, spinKmh);
			if (shownByGame && ++d.shownByGame <= 20) {
				REX::INFO("tyre dust: the game had switched {} of the dust nodes on (its area was attached), off again ({}, time {} for this model)", shownByGame, s.riding ? "riding" : "parked", d.shownByGame);
			}
		}

		// ------------------------------------------------------------------ smoke
		// Build 73: a worn engine smokes (agreed with Arli). Two add-on nodes in the mesh (tools\nifsplit\add_smoke.py) show the
		// game's dirty exhaust smoke, ADDN 84, that of the workshop generators and of some robots' broken parts. While she rides it
		// comes out of the tail pipe, behind her, parked beside the engine. Like the dust, the nodes are only shown and hidden.
		// Build 245: shown all the time, as the game does on the robots; how bad the engine is shows in the nodes' scale (Smoke.h).
		// (The Sentry Bots' smoke, ADDN 6, was looked at for it: 3 big puffs a second, so at the bike's size puffs again; this one is 18 small ones.)
		// The puffs belong to the game's one effect for everybody who uses it and stay where they were let out until they fade,
		// so hiding a node only stops new ones. The game switches such nodes on when it attaches the bike's area (see the dust),
		// so what should be off is checked on the node itself.
		void UpdateSmoke(RE::TESObjectREFR* a_ref, float a_dt)
		{
			auto&      s = S();
			auto&      m = s.smoke;
			const auto root = a_ref->Get3D();
			if (!root) {
				m.root = nullptr;
				m.found = false;
				return;
			}
			if (root != m.root) {
				static const RE::BSFixedString names[2]{ "MC_SmokeExhaust", "MC_SmokeEngine" };
				const float thick = m.thickLeft;
				m = {};
				m.thickLeft = thick;
				m.root = root;
				int n = 0;
				for (int i = 0; i < 2; ++i) {
					m.node[i] = root->GetObjectByName(names[i]);
					if (m.node[i]) {
						++n;
						m.node[i]->SetAppCulled(true);
					}
				}
				m.found = n > 0;
				REX::INFO("smoke: {} of 2 smoke points found in the bike mesh{}", n, n ? "" : " (old mesh: no smoke)");
			}
			if (!m.found) {
				return;
			}
			const bool broken = BikeWear::Broken(BikeLook::kEngine);
			m.thickLeft = broken ? std::max(0.0f, m.thickLeft - a_dt) : 0.0f;
			const float size = Smoke::Size(BikeWear::Worn(BikeLook::kEngine), broken, m.thickLeft);
			const int   level = size <= 0.0f ? 0 : !broken ? 1 : m.thickLeft > 0.0f ? 2 : 3;
			const int   from = s.riding ? 0 : 1;
			if (level != m.level || (level && from != m.from)) {
				const float left = std::max(0.0f, 100.0f - BikeWear::Of(BikeLook::kEngine));
				const auto  what = level == 0 ? std::string("none") :
				                   std::format("steady, {:.0f} % of its full size{}", 100.0f * size, level == 2 ? std::format(" for {:.0f} s, the engine just broke", m.thickLeft) : level == 3 ? ", the engine is broken" : "");
				REX::INFO("smoke: {}, engine at {:.1f} %{}", what, left, level ? (from == 0 ? ", from the tail pipe (riding)" : ", beside the engine (parked)") : "");
				m.level = level;
				m.from = from;
			}
			bool smoking = size > 0.0f;
			if (const auto node = m.node[from]; smoking && node) {
				const Vec3 at = ToMetres(node->world.translate);
				smoking = at.z > WaterAt(at, a_ref->GetParentCell());  // build 140: only from above the water (build 139 went by the depth at which the engine dies, deeper since its second test)
				if (smoking && node->parent && std::abs(node->local.scale - size) > 0.002f) {
					node->local.scale = size;
					PropagateWorld(node, node->parent->world, Cfg().renderTranspose);  // the parked bike isn't placed anew by itself
				}
			}
			++m.frames;
			m.onFrames += smoking ? 1 : 0;
			for (int i = 0; i < 2; ++i) {
				const bool want = smoking && i == from;
				const auto node = m.node[i];
				if (!node) {
					continue;
				}
				// The node itself is asked, never a copy of its state: the game switches them all on as it attaches an area and off as it lets one go
				// (4FD2A0, 4FD3F0). Up to build 244 the puffs switched ours on again by themselves.
				if (node->GetAppCulled() == want) {
					node->SetAppCulled(!want);
					if (want == m.on[i] && ++m.byGame <= 20) {
						REX::INFO("smoke: the game had switched a smoke point {} (its area was {}), {} again", want ? "off" : "on", want ? "let go" : "attached", want ? "on" : "off");
					}
				}
				m.on[i] = want;
			}
		}

		// ------------------------------------------------------------------ fusion core
		// Like power armor: the bike runs on a fusion core. Getting on with no
		// core in it takes one from the inventory and the rider puts it in: right hand to the hip, over the slot,
		// push, a fist on top. The core drains with time, throttle and distance; empty, it's used up.

		// a_pitchVariance: percent the pitch may be off, up or down; the game draws it anew each time. 0 = as the sound's record says
		void PlayOneShot(std::uint32_t a_formID, std::uint8_t a_pitchVariance = 0)
		{
			const auto form = RE::TESForm::GetFormByID(a_formID);
			const auto desc = form ? form->As<RE::BGSSoundDescriptorForm>() : nullptr;
			const auto am = RE::BSAudioManager::GetSingleton();
			const auto ref = CrateRef();
			const auto bike3D = ref ? ref->Get3D() : nullptr;
			if (!desc || !am) {
				REX::WARN("sound {:08X} not found", a_formID);
				return;
			}
			RE::BSSoundHandle h;
			if (am->GetSoundHandle(h, static_cast<RE::BSISoundDescriptor*>(desc), 0.0f, static_cast<std::uint32_t>(Cfg().soundFlags))) {
				if (bike3D) {
					h.SetObjectToFollow(bike3D);
				}
				if (a_pitchVariance > 0) {
					h.SetFrequencyVariance(a_pitchVariance);
				}
				h.Play();
			}
		}

		// Build 232: the hot engine ticks as it cools (EngineHeat.h: how hot, and when a tick falls). Also while the bike is parked, or she sits on it with the
		// engine off; each tick is a short sound of its own, so there is nothing to stop. Heard close by only; farther off none is played.
		void UpdateTicking(RE::TESObjectREFR* a_ref, float a_dt, double a_now)
		{
			auto&       s = S();
			auto&       h = s.heat;
			const auto& cfg = Cfg();
			const float days = DaysPassed();
			EngineHeat::Now in;
			in.runs = s.riding && EngineRunning();
			in.work = EngineHeat::Work(s.lastThrottle, s.vehicle.SpeedMS() * 3.6f);
			in.hoursPassed = h.days >= 0.0f ? std::max(days - h.days, 0.0f) * 24.0f : 0.0f;
			h.days = days;
			if (in.runs) {
				if (h.told && h.engine.Ticks()) {
					REX::INFO("ticking: the engine starts again after {:.0f} s, {} ticks, {} of them played (she was near)", h.engine.off, h.ticks, h.heard);
				}
				h.ran += a_dt;
				h.told = false;
				h.inWater = false;
				h.lookAt = 0.0;
			} else if (!h.told) {
				h.told = true;
				h.ticks = h.heard = 0;
				REX::INFO("ticking: the engine went off after {:.0f} s, {:.0f} % hot: {}", h.ran, 100.0f * h.engine.heat,
					h.engine.Ticks() ? std::format("ticks as it cools, {:.1f} a second at first", EngineHeat::Rate(h.engine.heat)) : "not hot enough to tick");
				h.ran = 0.0f;
			}
			const bool ticked = h.engine.Ticks();
			if (!in.runs && ticked && a_now >= h.lookAt) {
				h.lookAt = a_now + 0.5;
				h.inWater = BikeDepth() > cfg.waterEngineFromM;
			}
			in.inWater = h.inWater;
			const bool tick = h.engine.Step(in, a_dt, [] {
				static std::mt19937 dice{ std::random_device{}() };
				return std::uniform_real_distribution<float>(0.0f, 1.0f)(dice);
			});
			if (!in.runs && ticked && !h.engine.Ticks()) {
				REX::INFO("ticking: over after {:.0f} s, {} ticks, {} of them played (she was near){}", h.engine.off, h.ticks, h.heard, h.inWater ? "; it stands in water" : "");
			}
			if (!tick) {
				return;
			}
			++h.ticks;
			constexpr float kNear = 850.0f;  // units; the sound is gone at 800
			constexpr int   kDown = 1100;    // how much it is turned down, hundredths of a dB (build 233: 3 dB more than in 232, Arli)
			const auto      bike3D = a_ref->Get3D();
			const auto      player = Player();
			if (!cfg.soundEnabled || h.failed || !bike3D || !player || s.vehicle.SpeedMS() > 1.0f || player->GetPosition().GetDistance(a_ref->GetPosition()) > kNear) {
				return;
			}
			const auto dh = RE::TESDataHandler::GetSingleton();
			const auto form = dh ? dh->LookupForm<RE::BGSSoundDescriptorForm>(0x847, cfg.soundPlugin) : nullptr;
			const auto am = RE::BSAudioManager::GetSingleton();
			if (!form || !am) {
				h.failed = true;
				REX::WARN("ticking: sound 000847 in {} not found (or no audio manager); the engine doesn't tick", cfg.soundPlugin);
				return;
			}
			RE::BSSoundHandle sound;
			if (am->GetSoundHandle(sound, static_cast<RE::BSISoundDescriptor*>(form), 0.0f, static_cast<std::uint32_t>(cfg.soundFlags))) {
				sound.SetObjectToFollow(bike3D);
				sound.SetStaticAttenuation(static_cast<std::uint16_t>(kDown));
				h.heard += sound.Play();
			}
		}

		// ------------------------------------------------------------------ splashes (build 140)
		// PROGRESS.md section 6, 6b, step 2: the wheels splash, ripple and are heard in the water, all with the game's own. When, how big and how
		// loud is in WaterSplash.h. Nothing of it stays: each splash is one of the game's temporary effects, which end by themselves.

		// The function the game shows its splashes with (770680), called as it does for the player's own, in her update. In the game's flags 1
		// means one of three copies it keeps ready, shared with everybody's (none is shown while all three are in use): the wheels need more at
		// once, so theirs is 2, a copy of its own.
		bool ShowEffect(RE::TESObjectCELL* a_cell, const char* a_model, float a_seconds, const Vec3& a_at, float a_scale)
		{
			using func_t = RE::NiObject* (*)(RE::TESObjectCELL*, float, const char*, const RE::NiMatrix3&, const RE::NiPoint3&, float, std::uint32_t, RE::NiAVObject*);
			static REL::Relocation<func_t> func{ REL::ID(2212102) };
			const RE::NiMatrix3 turn = ToNi(VMath::Quat::AxisAngle({ 0, 0, 1 }, Smoke::Draw() * 6.2831853f).ToMat3());
			const RE::NiPoint3  at = ToGame(a_at);
			return func(a_cell, a_seconds, a_model, turn, at, a_scale, 2, nullptr) != nullptr;
		}

		// the game's own tasks: a ripple on the water, and a thing falling into it (splash, ripple and sound by how heavy it is)
		void QueueRipple(const Vec3& a_at)
		{
			using func_t = void (*)(RE::TaskQueueInterface*, float, const RE::NiPoint3*);
			static REL::Relocation<func_t> func{ REL::ID(2229242) };
			const RE::NiPoint3 at = ToGame(a_at);
			if (const auto queue = RE::TaskQueueInterface::GetSingleton()) {
				func(queue, 0.01f, &at);  // as much as the game's own splashes
			}
		}
		void QueueSplash(const Vec3& a_at, float a_weight)
		{
			using func_t = void (*)(RE::TaskQueueInterface*, float, const RE::NiPoint3*);
			static REL::Relocation<func_t> func{ REL::ID(2229241) };
			const RE::NiPoint3 at = ToGame(a_at);
			if (const auto queue = RE::TaskQueueInterface::GetSingleton()) {
				func(queue, a_weight, &at);
			}
		}

		void UpdateSplashes(RE::TESObjectREFR* a_ref, float a_dt)
		{
			auto&                   s = S();
			auto&                   w = s.water;
			const auto&             cfg = Cfg();
			const auto              cell = a_ref->GetParentCell();
			if (!s.awake || !cell || a_dt <= 0.0f) {
				return;  // asleep, the speed is the one it had when it was parked
			}
			const Vec3         vel = s.vehicle.Velocity();
			Vec3               at[2];
			WaterSplash::Wheel wheels[2];
			WheelsInWater(at, wheels);
			const auto out = w.splash.Step(wheels, -vel.z, a_dt);
			const auto onWater = [&](int a_i) { return Vec3{ at[a_i].x, at[a_i].y, w.surface }; };

			if (out.entry > 0.0f && (cfg.waterSplashes || cfg.waterSound)) {
				const bool heard = cfg.waterSound && cfg.soundEnabled;
				if (heard) {
					QueueSplash(onWater(out.entryWheel), out.entry);
				} else if (cfg.waterSplashes) {
					ShowEffect(cell, "Effects\\waterSplash.NIF", 1.0f, onWater(out.entryWheel), 1.0f);
				}
				REX::INFO("water: into it at {:.0f} km/h, falling at {:.1f} m/s: {} splash", std::hypot(vel.x, vel.y) * 3.6f, -vel.z, out.entry > 50.0f ? "a large" : out.entry > 25.0f ? "a middle" : "a small");
			}
			for (int i = 0; i < 2 && cfg.waterSplashes; ++i) {
				const auto& splash = out.wheel[i];
				if (splash.kind == WaterSplash::kNone) {
					continue;
				}
				const bool  spray = splash.kind == WaterSplash::kSpray;
				const float scale = splash.scale * cfg.waterSplashSize;
				const bool  shown = spray ? ShowEffect(cell, "Effects\\waterSplash.NIF", 1.0f, onWater(i), scale) :
				                            ShowEffect(cell, "Footsteps\\FootFXWaterLarge.nif", 0.15f, onWater(i), scale);
				QueueRipple(onWater(i));
				if (!shown) {
					static int told = 0;
					if (++told <= 5) {
						REX::WARN("water: the game showed no {} (cell {:08X})", spray ? "spray" : "wading splash", cell->GetFormID());
					}
					continue;
				}
				++(spray ? w.sprays : w.wades);
				w.biggest = std::max(w.biggest, spray ? scale : 0.0f);
			}
		}

		bool EngineRunning()
		{
			const auto& k = S().core;
			return BikeWear::Runs() && !GettingOnOrOff() && (!Cfg().coreEnabled || (k.present && k.charge > 0.0f && !Inserting()));
		}

		// Build 37: a fusion core she carries, found the way the game finds one for power armor: every stack of
		// them has its own charge in its extra data; one without any is a new, full core. The charge is a fraction, 0 to 1: the
		// Pip-Boy shows it times fNewBatteryCapacity (100). Builds 37 to 51 took it for a percentage: a core at 60 % came in as 0.6 %.
		struct CarriedCore
		{
			bool          found{ false };
			std::uint32_t stack{ 0 };  // which stack of cores in her inventory
			float         percent{ 0.0f };
		};

		RE::TESBoundObject* CoreObject()
		{
			const auto form = RE::TESForm::GetFormByID(Cfg().coreFormID);
			return form ? form->As<RE::TESBoundObject>() : nullptr;
		}

		// a_do(which stack, the charge of its cores in percent, how many they are) for every stack of cores she carries
		template <class Do>
		void EachCarriedCore(RE::PlayerCharacter* a_pc, const RE::TESBoundObject* a_core, Do&& a_do)
		{
			const auto list = a_pc ? a_pc->inventoryList : nullptr;
			if (!list || !a_core) {
				return;
			}
			const RE::BSAutoReadLock lock(list->rwLock);
			for (const auto& item : list->data) {
				if (item.object != a_core) {
					continue;
				}
				std::uint32_t index = 0;
				for (auto stack = item.stackData.get(); stack; stack = stack->nextStack.get(), ++index) {
					const float charge = stack->extra ? stack->extra->GetHealthPerc() : -1.0f;
					a_do(index, charge < 0.0f ? 100.0f : std::min(charge * 100.0f, 100.0f), static_cast<int>(stack->count));
				}
			}
		}

		// Build 153: the one with the least left in it, so the started ones are used up first (Arli: "if I have a core at 36% and a core at 100%,
		// I'd prefer to use up the 36% one first"); up to 152 the fullest, as power armor takes them. Empty ones are left alone.
		// a_shown: only among those that show this charge in the Modify screen; 0 = among all
		CarriedCore EmptiestCarriedCore(RE::PlayerCharacter* a_pc, const RE::TESBoundObject* a_core, int a_shown = 0)
		{
			CarriedCore best;
			EachCarriedCore(a_pc, a_core, [&](std::uint32_t a_stack, float a_percent, int) {
				if (a_percent > 0.0f && (!best.found || a_percent < best.percent) && (!a_shown || ModifyMenu::ShownCharge(a_percent) == a_shown)) {
					best = { true, a_stack, a_percent };
				}
			});
			return best;
		}

		// takes the carried core with the least left (see above) out of her inventory and puts it in the bike (present, with its own charge)
		bool TakeCarriedCore(const char* a_why, int a_shown = 0)
		{
			auto&      k = S().core;
			const auto pc = Player();
			const auto bound = CoreObject();
			const auto best = EmptiestCarriedCore(pc, bound, a_shown);
			if (!best.found) {
				REX::INFO("fusion core ({}): none carried{}", a_why, bound ? "" : " (core form not found)");
				return false;
			}
			const std::uint32_t have = pc->GetInventoryObjectCount(bound);
			{
				// like the game's own core change: no "removed" message
				const RE::PlayerCharacter::ScopedInventoryChangeMessageContext quiet(true, false);
				RE::TESObjectREFR::RemoveItemData rd(bound, 1);
				rd.reason = RE::ITEM_REMOVE_REASON::kNone;
				rd.stackData.push_back(best.stack);
				pc->RemoveItem(rd);
			}
			k.present = true;
			k.charge = best.percent;
			S().meter.countedAt = -1.0;  // one spare less
			REX::INFO("fusion core ({}): took one with {:.1f} % (stack {}; {} carried, {} left)", a_why, best.percent, best.stack, have,
				pc->GetInventoryObjectCount(bound));
			return true;
		}

		// build 52: the cores she carries for the Modify screen's list, those that show the same charge together, the fullest first
		std::vector<ModifyMenu::CarriedCores> ListCarriedCores()
		{
			std::map<int, int, std::greater<>> byCharge;
			EachCarriedCore(Player(), CoreObject(), [&](std::uint32_t, float a_percent, int a_count) {
				if (a_percent > 0.0f) {
					byCharge[ModifyMenu::ShownCharge(a_percent)] += a_count;
				}
			});
			std::vector<ModifyMenu::CarriedCores> out;
			for (const auto& [charge, count] : byCharge) {
				out.push_back({ charge, count });
			}
			return out;
		}

		std::string DescribeCarriedCores()
		{
			std::string out;
			for (const auto& c : ListCarriedCores()) {
				out += std::format(" {}x {} %", c.count, c.charge);
			}
			return out.empty() ? " none" : out;
		}

		// A core that comes out of the bike goes into her inventory like any other, with the charge it has left written on it the way
		// the game does it: the fraction in its extra data, nothing on a full one.
		void GiveCoreBack(RE::PlayerCharacter* a_pc, RE::TESBoundObject* a_core, float a_percent)
		{
			RE::BSTSmartPointer<RE::ExtraDataList> extra;
			if (a_percent < 100.0f) {
				extra = RE::BSTSmartPointer<RE::ExtraDataList>(new RE::ExtraDataList());
				extra->SetHealthPerc(a_percent / 100.0f);
			}
			const RE::PlayerCharacter::ScopedInventoryChangeMessageContext quiet(true, false);  // no "added" message, like above
			a_pc->AddObjectToContainer(a_core, std::move(extra), 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);
		}

		// build 52: what the player chose in the Modify screen's list of cores (ModifyMenu::CoreWork)
		std::optional<float> ChangeCore(int a_shown)
		{
			auto&       k = S().core;
			const auto& cfg = Cfg();
			const auto  pc = Player();
			const auto  bound = CoreObject();
			const bool  had = k.present;
			const float left = k.charge;
			if (!cfg.coreEnabled || !pc || !bound || Inserting() || (!a_shown && !had)) {
				return std::nullopt;
			}
			const auto before = DescribeCarriedCores();
			if (a_shown) {
				if (!TakeCarriedCore("Modify screen", a_shown)) {
					return std::nullopt;
				}
				PlayOneShot(cfg.coreInsertSound);
			} else {
				k.present = false;
				k.charge = 0.0f;
				pc->PlayPickUpSound(bound, true, false);  // the game has no sound for taking one out
			}
			if (had && left > 0.0f) {
				GiveCoreBack(pc, bound, left);
			}
			REX::INFO("fusion core (Modify screen): the bike {} -> {}; she carried{}, now{}", had ? std::format("{:.2f} %", left) : "none",
				k.present ? std::format("{:.2f} %", k.charge) : "none", before, DescribeCarriedCores());
			return k.present ? k.charge : -1.0f;
		}

		// none in the bike and none carried, but she wants to go
		void SayNoCore()
		{
			RE::SendHUDMessage::ShowHUDMessage("No Fusion Core", nullptr, false, false);
			PlayOneShot(Cfg().coreEmptySound);
			S().core.lastEmptySound = Platform::NowSeconds();
		}

		// ------------------------------------------------------------------ putting a core in (build 53, phase 4)

		// Getting on a bike without a core: for three seconds the player sees through her own eyes how she puts one in. It's the game's
		// own first-person animation for power armor, its sound included, with her left hand laid flat on the tank instead of on a wheel
		// (tools\posing\first_person\make_core_insert.py).
		// In first person the game draws only her arms. They hang on a body that stands at her position and tips over with the view, and
		// the camera sits in its head. So for these seconds she's put where the animation's core ends up exactly in the fuel cap, looking
		// down at it; the bike stands still meanwhile. Up to build 52 the plugin moved her right hand there itself, seen from outside.
		//
		// From the animation file: where the core's outer end comes to rest, measured from that body's root; how far below her view's
		// direction it points; when it's in; and when her hands are gone again.
		constexpr Vec3  kInsertEnd{ 0.0f, 49.33f, 116.69f };
		constexpr float kInsertDown = 0.1281f;  // 7.34 degrees
		constexpr float kInsertSeated = 2.333f;
		constexpr float kInsertLasts = 3.0f;

		bool Inserting() { return S().insert.phase != Insert::kNone; }

		// The core sits in the tank's fuel cap (made by tools\nifsplit\add_core.py): its outer end stands this far above
		// the rim (CORE_OUT there), and the hole goes the way SlotUpModel points.
		constexpr float kCoreOut = 1.75f;

		Vec3 CoreUp()
		{
			const Vec3 up = V3(Cfg().coreUpModel);
			return up.Length() > 1e-3f ? up.Normalized() : Vec3{ 0, 0, 1 };
		}

		// where the core's outer end is when it's in (bike model space)
		Vec3 CoreSeatedEnd()
		{
			return V3(Cfg().coreRingModel) + CoreUp() * kCoreOut;
		}

		// getting on a bike without a core; true if she's going to put one in by hand
		bool TryInsertCore(const char* a_why)
		{
			auto& s = S();
			if (!Cfg().coreEnabled || s.core.present || Inserting()) {
				return false;
			}
			if (!TakeCarriedCore(a_why)) {
				SayNoCore();
				return false;
			}
			const char* const why = !FindIdle(Idle::kCore) ? "its idle isn't in Roadworthy.esp" : RE::PowerArmor::ActorInPowerArmor(*Player()) ? "she's in power armor" : nullptr;
			if (why) {
				REX::INFO("core insert: in at once ({})", why);
				PlayOneShot(Cfg().coreInsertSound);
				return false;
			}
			s.insert = {};
			s.insert.phase = Insert::kReady;
			return true;
		}

		// the player's own view again, as they left it: from outside (a_outside), or through her own eyes
		void LeaveInsertView(bool a_outside)
		{
			auto&      v = S().insert;
			const auto cam = Camera();
			if (v.ownEyes) {
				Player()->data.angle.x = v.tiltBefore;
				SetViewHandlers(true);
				if (a_outside && cam && cam->QCameraEquals(RE::CameraState::kFirstPerson)) {
					if (const auto third = cam->GetState(RE::CameraState::k3rdPerson)) {
						cam->SetState(third.get());
						// the game begins this view behind her
						if (const auto tps = static_cast<RE::ThirdPersonState*>(third.get()); tps->freeRotationEnabled) {
							tps->freeRotation.x = v.lookBefore;
						}
					}
				}
			}
			v = {};
		}

		// Her arms go back to rest in 0.3 s: "idleStop" is the marker that ends this animation in its file too (MTBehavior's state
		// DynamicActivation). AIProcess::StopCurrentIdle did nothing here in build 53: the animation isn't the process's current idle.
		bool EndInsertAnimation()
		{
			static const RE::BSFixedString stop{ "idleStop" };
			return Player()->NotifyAnimationGraphImpl(stop);
		}

		// she gets off, the bike is gone or a save is being loaded while the core is going in. The bike has it either way.
		void StopInsert(bool a_stopAnimation)
		{
			auto& s = S();
			if (!Inserting()) {
				return;
			}
			const bool playing = a_stopAnimation && s.insert.phase == Insert::kPlay;
			REX::INFO("core insert: broken off after {:.2f} s (step {}){}", s.insert.t, static_cast<int>(s.insert.phase),
				!playing ? "" : EndInsertAnimation() ? "; the animation ends" : "; the game didn't take the end of the animation");
			if (!s.insert.ownEyes) {
				s.insert = {};
				return;
			}
			LeaveInsertView(!s.insert.fromFirst);
		}

		// The changes of view. They come before the game's update, so that the same frame is already drawn from the new place.
		void StepInsertView()
		{
			auto&      s = S();
			auto&      v = s.insert;
			const auto player = Player();
			if (v.over) {
				const auto high = player->currentProcess ? player->currentProcess->middleHigh : nullptr;
				REX::INFO("fusion core: in ({:.0f} %), engine on (the game's current idle: {:08X})", s.core.charge, high && high->currentIdle ? high->currentIdle->GetFormID() : 0);
				LeaveInsertView(!v.fromFirst);
				return;
			}
			if (v.phase != Insert::kReady || player->weaponState != RE::WEAPON_STATE::kSheathed) {
				return;
			}
			const auto cam = Camera();
			const auto first = cam ? cam->GetState(RE::CameraState::kFirstPerson) : RE::BSTSmartPointer<RE::TESCameraState>{};
			const auto third = cam ? cam->GetState(RE::CameraState::k3rdPerson) : RE::BSTSmartPointer<RE::TESCameraState>{};
			if (!first || !third) {
				return;
			}
			const auto  tps = static_cast<RE::ThirdPersonState*>(third.get());
			const bool  inside = cam->QCameraEquals(RE::CameraState::kFirstPerson);
			const Vec3  fwd = BodyRotation(s.vehicle.RenderRotation()).Col(1);
			const Vec3  up = CoreUp();  // bike model space: -Y is forward
			const float down = std::atan2(up.z, up.y) - kInsertDown - std::asin(std::clamp(fwd.z, -1.0f, 1.0f));
			v.tiltBefore = player->data.angle.x;
			v.lookBefore = inside || !tps->freeRotationEnabled ? player->data.angle.z : tps->freeRotation.x;
			player->data.angle.x = std::clamp(down, 0.5f, 1.5f);
			s.playerHeading = std::atan2(fwd.x, fwd.y);
			player->SetHeading(s.playerHeading);
			v.fromFirst = inside;
			if (!inside) {
				cam->SetState(first.get());
			}
			const int off = SetViewHandlers(false);
			REX::INFO("core insert: first person after {:.2f} s, from {}; looking toward {:.0f} deg, {:.1f} down; the player's own view was toward {:.0f}, {:.0f} down; look controls off: {} of 2", v.t,
				inside ? "first person" : "third person", s.playerHeading * 57.29578f, player->data.angle.x * 57.29578f, v.lookBefore * 57.29578f, v.tiltBefore * 57.29578f, off);
			v.ownEyes = true;
			v.phase = Insert::kAsk;
			v.t = 0.0f;
		}

		// once a frame, before the bike's own step
		void UpdateInsert(float a_dt)
		{
			auto&      v = S().insert;
			if (!Inserting() || v.over) {
				return;
			}
			v.t += a_dt;
			if (const auto cam = Camera(); v.ownEyes && cam && !cam->QCameraEquals(RE::CameraState::kFirstPerson)) {
				REX::WARN("core insert: something else changed the view after {:.2f} s; the core is in", v.t);
				LeaveInsertView(false);
				return;
			}
			const auto atOnce = [&](const char* a_why) {
				REX::WARN("core insert: in at once ({})", a_why);
				PlayOneShot(Cfg().coreInsertSound);
				v.over = v.ownEyes;
				if (!v.ownEyes) {
					v = {};
				}
			};
			switch (v.phase) {
			case Insert::kReady:
				if (v.t > 2.5f) {
					atOnce("her weapon isn't away");
				}
				return;
			case Insert::kAsk:
				if (v.tries > 0 && AnimationDriven()) {
					REX::INFO("core insert: the animation began after {:.0f} ms (asked for {} times)", v.t * 1000.0f, v.tries);
					v.phase = Insert::kPlay;
					v.t = 0.0f;
				} else if (v.t > 1.0f) {
					atOnce("the animation didn't start");
				} else if (v.tries == 0 || v.t - v.asked > 0.1f) {  // her arms may need a moment after the change of view
					PlayIdle(Idle::kCore);
					++v.tries;
					v.asked = v.t;
				}
				return;
			default:
				// the game's graph lets go of her 0.3 s before the file's end, at 2.77 s
				if (v.t < 2.6f && !AnimationDriven()) {
					REX::WARN("core insert: something ended the animation after {:.2f} s; the core is in", v.t);
					v.over = true;
				}
				v.over = v.over || v.t >= kInsertLasts;
				return;
			}
		}

		// Puts her, and with her the camera, where the animation's core meets the fuel cap. The game has just turned that body for this
		// frame; its root's place is measured from her position (D7C430), and the camera belongs at her position + the place of the body's
		// camera bone (FirstPersonState::Update, 10204F0).
		void PlaceInsertView(const RE::TESObjectREFR* a_ref)
		{
			auto&      v = S().insert;
			const auto player = Player();
			const auto cam = Camera();
			const auto body = player->Get3D(true);
			const auto bike3D = a_ref->Get3D();
			const auto first = cam ? cam->GetState(RE::CameraState::kFirstPerson) : RE::BSTSmartPointer<RE::TESCameraState>{};
			const auto eye = first ? *reinterpret_cast<RE::NiAVObject**>(reinterpret_cast<std::byte*>(first.get()) + 0x50) : nullptr;  // FirstPersonState's camera bone
			RE::NiNode* const root = cam ? cam->cameraRoot.get() : nullptr;
			if (!body || !bike3D || !eye || !root) {
				return;
			}
			const auto bike = ToXf(bike3D->world);
			const auto arms = ToXf(body->world);
			const Vec3 at = Apply(bike, CoreSeatedEnd()) - arms.R * (kInsertEnd * arms.s) - arms.t;
			const Vec3 view = at + FromNi(eye->world.translate);
			const auto ni = [](const Vec3& a_v) { return RE::NiPoint3{ a_v.x, a_v.y, a_v.z }; };
			if (v.placed) {
				v.worst = std::max(v.worst, root->world.translate.GetDistance(ni(view)));
			}
			v.at = ni(at);
			v.placed = true;
			player->SetPosition(v.at, true);
			QuietCharController();
			MoveCameraRoot(root, ni(view));
			if (v.phase == Insert::kPlay && v.t > 2.45f && !v.measured) {
				v.measured = true;
				static const RE::BSFixedString name{ "AnimObjectA" };
				const auto held = body->GetObjectByName(name);
				const Vec3 core = held ? arms.R.Transposed() * (FromNi(held->world.translate) - arms.t) : Vec3{};
				const Vec3 stands = bike.R.Transposed() * (at - bike.t), sees = bike.R.Transposed() * (view - bike.t);
				REX::INFO("core insert: the core is in; in the animation it's at ({:.2f}, {:.2f}, {:.2f}) (should be 0, 56.47, 115.77{}); from the bike's middle she stands at ({:.1f}, {:.1f}, {:.1f}), the camera is at ({:.1f}, {:.1f}, {:.1f}) looking {:.1f} deg down, the game's own place for it was {:.2f} units off at most; bone \"{}\"",
					core.x, core.y, core.z, held ? "" : ", not found", stands.x, stands.y, stands.z, sees.x, sees.y, sees.z, -std::asin(std::clamp(root->world.rotate[1].z, -1.0f, 1.0f)) * 57.29578f, v.worst, eye->name.c_str());
			}
		}

		void SayBroken(std::uint32_t a_parts)
		{
			RE::SendHUDMessage::ShowHUDMessage(std::format("Motorcycle {} broken", BikeWear::Names(a_parts)).c_str(), nullptr, false, false);
		}

		// build 202, for the log: one line each time the hand brake is let go: from what speed to what, how far the tail was out and how far she turned
		void NoteHandBrake(double a_now, const Moto::DriveInput& a_input)
		{
			auto&       s = S();
			auto&       h = s.handBrake;
			const auto& st = s.vehicle.State();
			const Vec3  ahead = st.rot.ToMat3().Col(1);
			const float heading = std::atan2(-ahead.x, ahead.y);
			const bool  held = s.riding && a_input.rearBrake && Cfg().handBrakeEnabled;
			const float kmh = std::hypot(st.vel.x, st.vel.y) * 3.6f;
			if (held && h.since < 0.0) {
				const int lines = h.lines, times = h.times;
				h = {};
				h.lines = lines;
				h.times = times + 1;
				h.since = a_now;
				h.from = st.pos;
				h.kmh = kmh;
				h.headed = heading;
			}
			if (h.since < 0.0) {
				return;
			}
			h.turned += std::remainder(heading - h.headed, 6.28318530718f);
			h.headed = heading;
			if (held) {
				++h.frames;
				h.gas += a_input.throttle;
				h.dirt += a_input.loose ? 1.0f : 0.0f;
				if (kmh > 6.0f) {
					const float slip = std::remainder(heading - std::atan2(-st.vel.x, st.vel.y), 6.28318530718f) * 57.29578f;
					h.slip = std::fabs(slip) > std::fabs(h.slip) ? slip : h.slip;
				}
				return;
			}
			if (h.kmh > 5.0f && h.lines < 200) {
				++h.lines;
				const float n = static_cast<float>(std::max(h.frames, 1));
				REX::INFO("hand brake {}: held {:.2f} s, {:.0f} -> {:.0f} km/h over {:.1f} m on {}, gas {:.0f} %; the nose up to {:.0f} deg off the path to the {}, turned {:.0f} deg", h.times, a_now - h.since, h.kmh, kmh,
					(st.pos - h.from).Length(), h.dirt > n * 0.5f ? "loose ground" : "hard ground", h.gas / n * 100.0f, std::fabs(h.slip), h.slip > 0.0f ? "left" : "right", std::fabs(h.turned) * 57.29578f);
			}
			h.since = -1.0;
		}

		void UpdateCore(float a_dt, double a_now, Moto::DriveInput& a_input)
		{
			auto&       s = S();
			auto&       k = s.core;
			const auto& cfg = Cfg();
			if (cfg.coreEnabled) {
				UpdateInsert(a_dt);
			}
			const float throttle = a_input.throttle;
			if (!EngineRunning()) {
				// no power: brakes and steering work, the throttle and reverse don't (Vehicle.cpp)
				a_input.power = false;
				if (throttle > 0.5f && k.lastThrottle <= 0.5f && !Inserting() && !GettingOnOrOff() && a_now - k.lastEmptySound > 1.5) {
					k.lastEmptySound = a_now;
					PlayOneShot(cfg.coreEmptySound);
					if (!BikeWear::Runs()) {
						SayBroken(1u << BikeLook::kEngine);
					}
				}
				k.lastThrottle = throttle;
				a_input.throttle = 0.0f;
				if (Inserting() || GettingOnOrOff()) {  // both hands are busy, or she isn't on it yet: the bike stands where it is
					a_input.brake = a_input.steer = 0.0f;
					a_input.handbrake = true;
				}
				return;
			}
			k.lastThrottle = throttle;
			if (!cfg.coreEnabled) {
				return;
			}
			const float km = s.vehicle.Velocity().Length() * a_dt / 1000.0f;
			// build 75: a pre-war engine uses two thirds of it, so a core lasts half as long again; build 138: all, half or none of it, as the tape says;
			// build 207: twice as much, and her perk Nuclear Physicist counts, by the value the game asks for power armor
			const auto her = Player();
			const auto rate = RE::TESForm::GetFormByID<RE::ActorValueInfo>(CoreDrain::kHerValue);
			k.hers = her && rate ? CoreDrain::Hers(her->GetActorValue(*rate)) : 1.0f;
			const float use = CoreDrain::Used({ cfg.coreDrainIdlePctPerMin, cfg.coreDrainThrottlePctPerMin, cfg.coreDrainPctPerKm }, a_dt, throttle, km, BikeWear::CoreUse(), Holotape::CoreUse(), k.hers);
			k.charge -= use;
			k.used += use;
			if (k.charge <= 0.0f) {
				k.charge = 0.0f;
				k.present = false;  // used up, like a depleted power armor core
				if (TakeCarriedCore("the last one is used up")) {
					PlayOneShot(cfg.coreInsertSound);  // the next one goes in by itself and the engine runs on
				} else {
					REX::INFO("fusion core: depleted, engine off");
					RE::SendHUDMessage::ShowHUDMessage("Fusion Core depleted", nullptr, false, false);
					PlayOneShot(cfg.coreDepletedSound);
					a_input.throttle = 0.0f;
					a_input.power = false;
				}
			}
		}

		// ------------------------------------------------------------------ riding into people and creatures (build 157)
		// The rays and the collision leave actors out, so who the bike meets is worked out here from the room the game says they take up. Who counts,
		// how hard and what it costs: Ram.h. What happens to them is the game's own: the hit as for anything that hits an actor (CBE230 does the same
		// for a thing flung at one), with her as the one who did it, and the knock-down an explosion gives (it asks itself whether that one can be).

		void LookForBodies(double a_now)
		{
			auto& s = S();
			auto& ram = s.ram;
			ram.near.clear();
			std::erase_if(ram.lately, [&](const auto& a_one) { return a_one.second <= a_now; });
			const auto lists = RE::ProcessLists::GetSingleton();
			const auto her = Player();
			if (!s.riding || Cfg().hitDamage <= 0.0f || !lists || !her) {
				return;
			}
			const Vec3 at = s.vehicle.State().pos;
			for (const auto& handle : lists->highActorHandles) {
				const auto who = handle.get();
				if (!who || who.get() == her || who.get() == g_passenger.load(std::memory_order_relaxed) || !who->currentProcess || !who->race) {
					continue;
				}
				const Vec3 feet = ToMetres(who->data.location);
				if (std::hypot(feet.x - at.x, feet.y - at.y) > 8.0f || std::fabs(feet.z - at.z) > 8.0f || !who->Get3D() || who->GetParentCell() == nullptr) {
					continue;
				}
				constexpr std::int32_t kImmobile = 1 << 9;  // the race's flag
				static const auto      creature = RE::TESForm::GetFormByID<RE::BGSKeyword>(0x00013795);   // ActorTypeCreature
				static const auto      stag = RE::TESForm::GetFormByID<RE::BGSKeyword>(0x00090E55);       // ActorTypeRadStag
				static const auto      turret = RE::TESForm::GetFormByID<RE::BGSKeyword>(0x000B2BF3);     // ActorTypeTurret
				constexpr std::uint32_t kVertibird = 0x000D77E3;                                          // VertibirdRace
				const auto&            race = *who->race;
				const auto             has = [&](const RE::BGSKeyword* a_word) { return a_word && race.HasKeyword(a_word); };
				Ram::Who               is;
				is.size = static_cast<int>(race.data.raceSize);
				is.fixed = (race.data.flags & kImmobile) != 0 || has(turret) || race.GetFormID() == kVertibird;
				is.out = who->IsDead(false) || who->knockState != 0;
				is.creature = has(creature);
				is.stag = has(stag);
				if (is.out || is.fixed) {
					continue;
				}
				is.hostile = who->GetHostileToActor(her);
				const auto what = Ram::Of(is);
				if (what == Ram::What::kNothing) {
					continue;
				}
				using scale_t = float (*)(const RE::TESObjectREFR*);
				static REL::Relocation<scale_t> scale{ REL::ID(2200892) };
				const float k = scale(who.get());
				const auto  low = who->GetBoundMin() * k, high = who->GetBoundMax() * k;
				ram.near.push_back({ handle, is, what, Ram::Box::Make(feet, who->data.angle.z, ToMetres(low), ToMetres(high)) });
			}
		}

		// The big ones for the bike's collision, as NearSolids for what is solid
		int NearBodies(const Vec3& a_centre, float a_radius, Vec3* a_points, int a_max)
		{
			auto& s = S();
			int   n = 0;
			for (const auto& one : s.ram.near) {
				Vec3 spot;
				if (n >= a_max || one.what != Ram::What::kWall || !one.box.Nearest(a_centre, spot)) {
					continue;
				}
				const float distance = (a_centre - spot).Length();
				if (distance >= a_radius) {
					continue;
				}
				a_points[n++] = spot;
				if (distance < s.solid.nearest) {
					s.solid.nearest = distance;
					s.solid.layer = 30;  // for the log: a walking body's
					const auto who = one.who.get();
					s.solid.ref = who ? who->GetFormID() : 0;
					s.solid.base = who && who->GetObjectReference() ? who->GetObjectReference()->GetFormID() : 0;
					s.solid.at = spot;
				}
			}
			return n;
		}

		// The game's own hit, as it does it for a thing that has struck an actor: filled, weighed, judged (is it deadly?) and handed to its list of
		// things to do, which hurts the actor on the main thread
		void Hurt(const RE::ActorHandle& a_handle, RE::Actor* a_who, const Vec3& a_at, const Vec3& a_speed, float a_damage)
		{
			static REL::Relocation<RE::HitData* (*)(void*)>               make{ REL::ID(2236839) };
			static REL::Relocation<void (*)(RE::HitData*)>                end{ REL::ID(2236841) };
			static REL::Relocation<void (*)(RE::HitData*, bool)>          weigh{ REL::ID(2236862) };
			static REL::Relocation<void (*)(RE::HitData*)>                judge{ REL::ID(2236865) };
			static REL::Relocation<void (*)(RE::Actor*, RE::HitData*)>    send{ REL::ID(2231111) };
			alignas(16) std::byte room[sizeof(RE::HitData)]{};
			const auto            hit = make(room);
			const auto            place = reinterpret_cast<float*>(room);  // where, the way it was facing, and how fast (0x00, 0x10, 0x20)
			const RE::NiPoint3    at = ToGame(a_at);
			const Vec3            back = -Vec3{ a_speed.x, a_speed.y, 0.0f }.Normalized();
			place[0] = at.x, place[1] = at.y, place[2] = at.z;
			place[4] = back.x, place[5] = back.y, place[6] = 0.0f;
			place[8] = a_speed.x, place[9] = a_speed.y, place[10] = a_speed.z;
			hit->aggressor = RE::PlayerCharacter::GetPlayerHandle();
			hit->target = a_handle;
			hit->healthDamage = hit->totalDamage = a_damage;
			weigh(hit, true);
			judge(hit);
			if (hit->totalDamage > 0.0f) {
				send(a_who, hit);
			}
			end(hit);
		}

		float FullHealth(RE::Actor* a_who)
		{
			const auto av = RE::ActorValue::GetSingleton();
			return av && av->health ? a_who->GetPermanentActorValue(*av->health) : 100.0f;
		}

		const char* Name(RE::Actor* a_who)
		{
			const auto base = a_who->GetObjectReference();
			const auto name = base ? RE::TESFullName::GetFullName(*base) : std::string_view{};
			return name.empty() ? "someone" : name.data();
		}

		bool HitLately(const RE::ActorHandle& a_handle)
		{
			return std::ranges::any_of(S().ram.lately, [&](const auto& a_one) { return a_one.first == a_handle; });
		}

		// A big one the bike has just run into: that blow hurts it as well (the bike's own part of it is the crash, as with any wall)
		void HurtWhatStoppedIt(float a_speed)
		{
			auto&      s = S();
			const auto kmh = a_speed * 3.6f;
			const auto at = s.vehicle.State().pos;
			const auto ahead = s.vehicle.State().rot.ToMat3().Col(1);
			for (const auto& one : s.ram.near) {
				if (one.what != Ram::What::kWall || Ram::Gap(one.box, at, ahead) > 0.5f) {
					continue;
				}
				const auto who = one.who.get();
				if (!who) {
					continue;
				}
				const float full = FullHealth(who.get());
				const float damage = Ram::Hurts(one.is) && !HitLately(one.who) ? Ram::Damage(kmh, full) * Cfg().hitDamage : 0.0f;
				REX::INFO("ridden into: {} {:08X} (size {}, {}) stopped the bike, {:.0f} km/h; damage {:.0f} of {:.0f}", Name(who.get()), who->GetFormID(), one.is.size,
					one.is.hostile ? "hostile" : "not hostile", kmh, damage, full);
				if (damage > 0.0f) {
					s.ram.lately.emplace_back(one.who, Platform::NowSeconds() + Ram::kAgain);
					Hurt(one.who, who.get(), one.box.middle, ahead * a_speed, damage);
				}
				return;
			}
		}

		void HitBodies(double a_now)
		{
			auto&       s = S();
			const auto& cfg = Cfg();
			for (const auto& one : s.ram.near) {
				const auto& st = s.vehicle.State();
				const Vec3  ahead = st.rot.ToMat3().Col(1);
				if (one.what != Ram::What::kKnock || !Ram::Level(one.box, st.pos.z - s.vehicle.StandingHeight()) || Ram::Gap(one.box, st.pos, ahead) > 0.0f) {
					continue;
				}
				const Vec3  speed = s.vehicle.Velocity();
				const float kmh = Ram::Closing(one.box, st.pos, speed);
				const auto  who = one.who.get();
				if (kmh < Ram::kFromKmh || HitLately(one.who) || !who) {
					continue;
				}
				s.ram.lately.emplace_back(one.who, a_now + Ram::kAgain);
				const float full = FullHealth(who.get());
				const float damage = Ram::Damage(kmh, full) * cfg.hitDamage;
				const auto  from = ToGame(Ram::From(one.box, speed));
				const float away = Ram::Throw(kmh / 3.6f);
				// first the fall, then the hurt: the game knocks nobody down who is dead already
				using knock_t = void (*)(RE::AIProcess*, RE::Actor*, const RE::NiPoint3*, float);
				static REL::Relocation<knock_t> knock{ REL::ID(2232384) };
				knock(who->currentProcess, who.get(), &from, away);
				Hurt(one.who, who.get(), one.box.middle, speed, damage);
				s.vehicle.LoseSpeed(Ram::Slows(one.is.size));
				s.shake.shaker.Begin(Rumble::kCrash, Rumble::Share(kmh, Rumble::kCrashKmh, 60.0f));  // build 198
				constexpr std::uint32_t kFlesh = 0x00092C90, kMetal = 0x00096448;  // FXMeleeMetalImpactLargeFlesh, PHYBodyMetalMediumH
				static const auto       robot = RE::TESForm::GetFormByID<RE::BGSKeyword>(0x0002CB73);
				if (cfg.soundEnabled) {
					PlayOneShot(robot && who->race && who->race->HasKeyword(robot) ? kMetal : kFlesh, 10);
				}
				const float harm = Holotape::Damage() ? Ram::Wear(kmh, one.is.size) * std::max(cfg.crashDamage, 0.0f) : 0.0f;
				const auto  broken = BikeWear::BrokenParts();
				if (harm > 0.0f) {
					ShareOut(harm, Moto::Impact::kFront);
				}
				REX::INFO("ridden into: {} {:08X} (size {}, {}) at {:.0f} km/h: damage {:.0f} of {:.0f}, thrown at {:.1f} m/s; the bike {:.0f} km/h after it, worn {:.1f} %",
					Name(who.get()), who->GetFormID(), one.is.size, one.is.hostile ? "hostile" : "a radstag", kmh, damage, full, away, s.vehicle.SpeedMS() * 3.6f, harm);
				TellBroken(broken, s.riding);
			}
		}

		// a blow's damage (percent for the part that gets the most) given to the parts
		void ShareOut(float a_harm, Moto::Impact::Kind a_kind)
		{
			std::array<float, BikeLook::kParts> takes;  // first all of them: the frame is as it was before this blow
			for (std::size_t i = 0; i < takes.size(); ++i) {
				takes[i] = a_harm * BikeWear::kShare[a_kind][i] * BikeWear::PassedOn(i) * BikeWear::Toughness(i);  // pre-war: half
			}
			for (std::size_t i = 0; i < takes.size(); ++i) {
				BikeWear::Take(i, takes[i]);
			}
		}

		// Build 55: what this frame did to the parts. Blows count with or without her on it; being put somewhere is none (Vehicle.cpp).
		constexpr std::uint32_t kPerkSound = 0x00214B80;  // UIPerkMenuChoosePerkFirstRank: what the perk chart plays as a perk is taken

		void UpdateWear(float a_dt)
		{
			auto&        s = S();
			const auto&  cfg = Cfg();
			const auto   broken = BikeWear::BrokenParts();
			// Build 58: a crash is heard once, as soon as it is hard enough, not when it's over and measured
			const auto hear = [&](float a_speed) {
				const auto sound = BikeWear::CrashSound(a_speed);
				if (!sound || s.crashHeard) {
					return;
				}
				s.crashHeard = true;
				if (cfg.soundEnabled) {
					PlayOneShot(sound, BikeWear::kCrashPitch);
					REX::INFO("crash: {:.0f} km/h so far, sound {:08X}", a_speed * 3.6f, sound);
				}
			};
			Moto::Impact blow;
			while (s.vehicle.TakeImpact(blow)) {
				if (blow.kind != Moto::Impact::kLanding) {
					hear(blow.speed);
					s.crashHeard = false;  // this one is over; the next may have begun in the same frame
					s.shake.shaker.Crashing(blow.speed);  // build 198
				} else {
					s.shake.shaker.Landed(blow.speed);
					if (auto& k = s.core; s.riding && k.present && Mods::Works(Mods::kKineticDynamo)) {  // build 227
						const float was = k.charge;
						k.charge = std::min(was + Mods::Landed(blow.speed), std::max(was, 100.0f));
						if (k.charge > was) {
							REX::INFO("kinetic dynamo: {:.0f} km/h down, the core from {:.2f} to {:.2f} %", blow.speed * 3.6f, was, k.charge);
						}
					}
				}
				if (const auto sound = BikeWear::LandingSound(blow); sound && cfg.soundEnabled) {
					PlayOneShot(sound);
					REX::INFO("landing: {:.0f} km/h down, sound {:08X}", blow.speed * 3.6f, sound);
				}
				if (blow.kind != Moto::Impact::kLanding) {
					HurtWhatStoppedIt(blow.speed);  // build 157
				}
				const float harm = Holotape::Damage() ? BikeWear::Harm(blow) * std::max(cfg.crashDamage, 0.0f) : 0.0f;
				if (harm <= 0.0f) {
					continue;
				}
				ShareOut(harm, blow.kind);
				constexpr const char* kinds[Moto::Impact::kKinds]{ "head-on", "from the side", "backwards", "landing" };
				REX::INFO("wear: {} took {:.0f} km/h away, up to {:.1f} % damage; left: {}", kinds[blow.kind], blow.speed * 3.6f, harm, BikeWear::Conditions());
			}
			const float crash = s.vehicle.CrashSoFar();
			s.shake.shaker.Crashing(crash);  // build 198
			if (crash > 0.0f) {
				hear(crash);
			} else {
				s.crashHeard = false;
			}
			if (s.riding && s.vehicle.WheelsInContact() > 0) {  // build 225
				if (const auto perk = Distance::Ride(s.vehicle.SpeedMS(), a_dt); perk != Distance::kPerks) {
					const auto& kind = Distance::kKinds[perk];
					RE::SendHUDMessage::ShowHUDMessage(kind.note, nullptr, false, false);
					PlayOneShot(kPerkSound);
					REX::INFO("ride perks: {} after {:.1f} miles", kind.name, Distance::Miles());
				}
			}
			if (s.riding && s.vehicle.WheelsInContact() > 0 && Holotape::Damage()) {
				const float life = (BikeWear::PreWar(BikeLook::kWheels) ? cfg.wheelsPreWarKm : cfg.wheelsOldKm) * Distance::WheelLife();
				// build 216: by the rubber left on the ground, not only by the distance (TyreWear.h)
				const TyreWear::Tyres tyres{ s.vehicle.SpeedMS(), s.vehicle.WheelSpin(), s.vehicle.RearLocked(), s.vehicle.SideSlide() };
				BikeWear::Take(BikeLook::kWheels, TyreWear::Worn(tyres, a_dt, life));
				s.tread.Add(tyres, a_dt, life);
			} else if (!s.riding && s.tread.rolled > 0.0f) {
				REX::INFO("wear: the wheels in this ride: {:.0f} m rolled, {:.0f} m spinning, {:.0f} m locked, {:.0f} m sliding sideways: {:.2f} % worn, {:.2f} of it by spinning and sliding; {:.1f} left",
					s.tread.rolled, s.tread.spun, s.tread.locked, s.tread.slid, s.tread.worn, s.tread.byScrubbing, 100.0f - BikeWear::Of(BikeLook::kWheels));
				s.tread = {};
			}
			TellBroken(broken, s.riding);
		}

		// Build 71: pieces fly off the parts that have just broken (Pieces.h)
		void ThrowPieces(std::uint32_t a_parts)
		{
			const auto ref = CrateRef();
			const auto root = ref ? ref->Get3D() : nullptr;
			if (!root) {
				return;
			}
			if (Cfg().soundEnabled) {
				PlayOneShot(BikeWear::kBreakSound);
			}
			const Vec3 speed = S().awake ? S().vehicle.Velocity() : Vec3{};  // asleep, it is the one it had when it was parked
			Pieces::Throw(a_parts, root, S().riding && Player() ? Player()->GetParentCell() : ref->GetParentCell(), ToGame(speed));
		}

		// A part has just broken. Only the engine stops the bike: it goes off like with a used up core and the bike rolls out. The
		// others make it ride badly (BikeWear::Work). a_before: what was broken before (BikeWear::BrokenParts)
		void TellBroken(std::uint32_t a_before, bool a_say)
		{
			const auto fresh = BikeWear::BrokenParts() & ~a_before;
			if (!fresh) {
				return;
			}
			REX::INFO("wear: broken: {} (before: {}); the bike {}", BikeWear::Names(fresh), a_before ? BikeWear::Names(a_before) : "nothing",
				BikeWear::Runs() ? "still runs" : "doesn't run until the engine is repaired");
			ThrowPieces(fresh);
			if (fresh & (1u << BikeLook::kEngine)) {
				S().smoke.thickLeft = Smoke::kThickSeconds;  // at full size for a minute
			}
			if (a_say) {
				SayBroken(fresh);
			}
			S().shake.shaker.Begin(Rumble::kBreak);  // build 198
			if (S().riding && fresh & (1u << BikeLook::kEngine)) {
				PlayOneShot(Cfg().coreDepletedSound);
			}
		}

		// Build 142: water gets into the running engine, its sound slows down (build 144), it wears and breaks (WaterEngine.h). The bike
		// rides as with a dry engine (Arli). Broken it is like from anything else (TellBroken), to be repaired with X Modify.
		void UpdateWaterEngine(float a_dt, double a_now)
		{
			auto&       s = S();
			auto&       w = s.engineWater;
			auto&       e = w.engine;
			const auto& cfg = Cfg();
			if (!s.riding) {
				return;  // parked it stays as it is; getting on out of the water, it has dried (GetOn)
			}
			const bool  harm = Holotape::Damage();
			const float was = e.water;
			const float in = e.Step(s.water.depth, cfg.waterEngineFromM, cfg.waterEngineTime, EngineRunning(), harm, BikeWear::Toughness(BikeLook::kEngine), a_dt);
			if (was <= 0.0f && e.water <= 0.0f) {
				return;
			}
			if (was <= 0.0f) {
				w.most = w.wore = 0.0f;
				w.since = a_now;
				REX::INFO("engine: water gets in, {:.2f} m deep at {:.0f} km/h; engine at {:.1f} %{}", s.water.depth, s.vehicle.SpeedMS() * 3.6f, 100.0f - BikeWear::Of(BikeLook::kEngine), harm ? "" : " (damage is off)");
			}
			w.most = std::max(w.most, e.water);
			w.ready = harm && (w.ready || e.water > 0.1f);
			if (harm && in > 0.0f) {
				const auto  before = BikeWear::BrokenParts();
				const float wear = in * std::max(cfg.waterEngineWear, 0.0f);
				w.wore += wear;
				BikeWear::Take(BikeLook::kEngine, e.Full() ? 100.0f : wear);
				if (BikeWear::Broken(BikeLook::kEngine)) {
					REX::INFO("engine: broken by the water after {:.1f} s ({:.0f} % full, {:.2f} m deep, {:.0f} km/h)", a_now - w.since, 100.0f * e.water, s.water.depth, s.vehicle.SpeedMS() * 3.6f);
					w = {};  // repaired, it starts dry again
				}
				TellBroken(before, true);
			} else if (e.water <= 0.0f) {
				REX::INFO("engine: dry again after {:.1f} s: it was up to {:.0f} % full and lost {:.1f} %, now at {:.1f} %",
					a_now - w.since, 100.0f * w.most, w.wore, 100.0f - BikeWear::Of(BikeLook::kEngine));
				w = {};
			}
		}

		// Build 226: a chem she carries is used the way the game's own Medic Pump uses a Stimpak: its script's EquipItem (10F8590), which puts the step for it (0x85,
		// CA8240) into the game's queue (C4CEC0, ID 2229317). So the chem does all it does from the Pip-Boy. The last of the two switches leaves out
		// the game's own line "... was equipped"; a chem's sound comes either way (CAD0A0).
		constexpr std::uint32_t kJet = 0x000366C5, kStimpak = 0x00023736;

		std::uint32_t CountOf(std::uint32_t a_chem)
		{
			const auto form = RE::TESForm::GetFormByID(a_chem);
			const auto item = form ? form->As<RE::TESBoundObject>() : nullptr;
			return item && Player() ? Player()->GetInventoryObjectCount(item) : 0;
		}

		void UseChem(std::uint32_t a_chem, const char* a_says)
		{
			const auto pc = Player();
			const auto queue = RE::TaskQueueInterface::GetSingleton();
			const auto form = RE::TESForm::GetFormByID(a_chem);
			const auto item = form ? form->As<RE::TESBoundObject>() : nullptr;
			const auto count = CountOf(a_chem);
			if (!pc || !queue || !item || count == 0) {
				REX::WARN("injector: {:08X} not used ({})", a_chem, !pc ? "no player" : !queue ? "no task queue" : !item ? "no such item" : "none left");
				return;
			}
			const RE::ObjectRefHandle who = pc->GetHandle();
			using use_t = void (*)(RE::TaskQueueInterface*, const RE::ObjectRefHandle&, RE::TESBoundObject*, bool, bool);
			static REL::Relocation<use_t> use{ REL::ID(2229317) };
			use(queue, who, item, false, true);
			REX::INFO("injector: one of {} {:08X} used (the game's own step for it, queued)", count, a_chem);
			RE::SendHUDMessage::ShowHUDMessage(std::format("{} ({} left)", a_says, count - 1).c_str(), nullptr, false, false);
		}

		// Build 226: the injector in the handlebar's grips (Injector.h, Mods.h)
		void UpdateInjector(float a_dt)
		{
			auto&      s = S();
			const auto pc = Player();
			const auto av = RE::ActorValue::GetSingleton();
			if (!s.riding || !pc || !av || !av->health || pc->IsDead(false)) {
				return;
			}
			const float health = pc->GetActorValue(*av->health), whole = pc->GetPermanentActorValue(*av->health);
			const bool  heavy = s.injector.Step(health, whole, a_dt);
			if (Mods::Works(Mods::kMedicPump) && s.pump.Step(health, whole, s.injector.lost, a_dt)) {  // build 227
				const auto count = CountOf(kStimpak);
				REX::INFO("medic pump: {:.0f} of {:.0f} health left, {:.0f} lost within 3 s; she has {} Stimpaks", health, whole, s.injector.lost, count);
				if (count > 0) {
					UseChem(kStimpak, "Medic Pump used a Stimpak");
				} else {
					s.pump.Empty();
					RE::SendHUDMessage::ShowHUDMessage("The Medic Pump is out of Stimpaks", nullptr, false, false);
				}
			}
			if (!heavy) {
				return;
			}
			if (!Mods::Works(Mods::kJetInjector)) {
				REX::INFO("injector: {:.0f} of {:.0f} health lost within 3 s, {:.0f} left; {}", s.injector.lost, whole, health,
					Mods::On(BikeLook::kFork) == Mods::kJetInjector ? "the fork is broken, so it does nothing" : "none on the bike");
				return;
			}
			const auto count = CountOf(kJet);
			REX::INFO("injector: {:.0f} of {:.0f} health lost within 3 s, {:.0f} left; she has {} Jet", s.injector.lost, whole, health, count);
			if (count > 0) {
				UseChem(kJet, "Jet Injector used a Jet");
			} else {
				RE::SendHUDMessage::ShowHUDMessage("The Jet Injector is out of Jet", nullptr, false, false);
			}
		}

		// Build 66: what shots and explosions do to the bike (Gunfire.h notices them, BikeWear.h has the rules). A bullet's line is
		// followed through the bike's own parts; what counts is the first one on it, the one that is seen there.
		void UpdateHits(RE::TESObjectREFR* a_bike)
		{
			const auto hits = Gunfire::Take();
			const auto root = a_bike->Get3D();
			if (hits.empty() || !root || !Holotape::Damage()) {
				return;
			}
			using Gunfire::Hit;
			const auto broken = BikeWear::BrokenParts();
			const auto bike = ToXf(root->world);
			const auto inBike = [&](const Vec3& a_v) {
				const Vec3 v = bike.R.Transposed() * a_v;
				return BikeShape::Vec{ v.x, v.y, v.z };
			};
			for (const auto& hit : hits) {
				const bool blast = hit.kind == Hit::kExplosion || hit.kind == Hit::kExplosionOnHer;
				const auto at = inBike((FromNi(hit.at) - bike.t) / bike.s);
				const auto way = inBike(FromNi(hit.way));
				BikeShape::Order parts;
				if (!blast) {
					// one that hits her is taken by the part nearest to it; everything else is on the line of the bullet
					parts = hit.kind == Hit::kOnHer || FromNi(hit.way).Length() < 1e-3f ? BikeShape::Around(at) : BikeShape::Along(at, way);
				}
				const auto takes = blast ? BikeWear::Blast(hit.damage, Mods::BlastShare()) : BikeWear::Shot(hit.damage, parts);
				for (std::size_t i = 0; i < takes.size(); ++i) {
					BikeWear::Take(i, takes[i]);
				}
				static int logged = 0;
				if (logged < 500) {
					++logged;
					constexpr const char* kinds[]{ "shot", "explosion", "hit on her", "explosion at her" };
					std::string           what;
					for (std::size_t i = 0; i < takes.size(); ++i) {
						if (takes[i] > 0.0f) {
							what += std::format(" {} {:.1f}", BikeWear::kNames[i], takes[i]);
						}
					}
					REX::INFO("hit: {}, damage {:.1f} from {:08X}, at ({:.0f}, {:.0f}, {:.0f}) going ({:.2f}, {:.2f}, {:.2f}):{} %; left: {}", kinds[hit.kind], hit.damage, hit.from,
						at[0], at[1], at[2], way[0], way[1], way[2], what.empty() ? " nothing 0" : what, BikeWear::Conditions());
				}
			}
			TellBroken(broken, true);
		}

		// shows the core in its slot (while she puts one in: from the moment it's there)
		void UpdateCoreNode(RE::TESObjectREFR* a_ref)
		{
			auto&      k = S().core;
			const auto root = a_ref->Get3D();
			if (!root) {
				k.root = nullptr;
				k.node = nullptr;
				return;
			}
			if (root != k.root) {
				static const RE::BSFixedString name{ "MC_Core" };
				k.root = root;
				k.node = root->GetObjectByName(name);
				if (k.node) {
					k.shown = !k.node->GetAppCulled();
				}
				REX::INFO("fusion core: slot {} in the bike mesh", k.node ? "found" : "NOT found (old mesh)");
			}
			if (!k.node) {
				return;
			}
			const auto& v = S().insert;
			const bool  seated = !Inserting() || (v.phase == Insert::kPlay && v.t >= kInsertSeated);
			const bool  show = !Cfg().coreEnabled || (k.present && seated);
			if (show != k.shown) {
				k.shown = show;
				k.node->SetAppCulled(!show);
			}
		}

		// ------------------------------------------------------------------ headlight
		// Build 76 (agreed with Arli): the round lamp under the handlebars shines while she rides with a core that has charge, in the type
		// fitted in the Modify screen (Headlight.h). It's the game's own light, made from the type's light record by the function that
		// makes the Pip-Boy light (2198256, called by ShowPipboyLight D769C0 with the same arguments): it hangs a light on a node, here the
		// mesh's MC_Headlight, which turns with the bars, and adds it to the scene's lights. It goes the way the Pip-Boy light goes: out of
		// the scene's lights (2317464), off its node, and the two references let go. Nothing of it is in the save: it is put out before a
		// save is loaded and whenever the bike's 3D changes or goes. The glass shows the type's glow (tools\nifsplit\add_headlight.py),
		// only shown and hidden.

		// the type's light record, if it's there
		RE::TESForm* LampRecord(std::size_t a_type)
		{
			const auto& kind = Headlight::kKinds[a_type];
			const auto  dh = RE::TESDataHandler::GetSingleton();
			const auto  form = kind.ours ? (dh ? dh->LookupForm(kind.light, Cfg().splitPlugin) : nullptr) : RE::TESForm::GetFormByID(kind.light);
			return form && form->GetFormType() == RE::ENUM_FORM_ID::kLIGH ? form : nullptr;
		}

		// a light of the game's from its record, hung on a node of the bike and in the scene (build 188: the headlight and the tail light)
		RE::NiLight* MakeLight(RE::TESForm* a_record, RE::NiNode* a_node, RE::NiRefObject*& a_scene)
		{
			using make_t = RE::NiLight* (*)(RE::TESForm*, RE::TESObjectREFR*, RE::NiNode*, bool, bool, bool, RE::NiRefObject**, float, bool);
			static REL::Relocation<make_t> make{ REL::ID(2198256) };
			static REL::Relocation<float*> bias{ REL::ID(1111173) };  // what the game passes here; only lights with shadows use it
			a_scene = nullptr;
			const auto light = make(a_record, nullptr, a_node, true, true, false, &a_scene, *bias, false);
			if (!light && a_scene) {
				a_scene->DecRefCount();
				a_scene = nullptr;
			}
			return light;
		}

		// and taken out again; what was unusual about it, for the log
		std::string TakeLight(RE::NiPointer<RE::NiLight>& a_light, RE::NiRefObject*& a_scene)
		{
			std::string how;
			if (a_scene) {
				using remove_t = void (*)(void*, RE::NiRefObject**);
				static REL::Relocation<remove_t> remove{ REL::ID(2317464) };  // ShadowSceneNode: a light out of its lights (under its lock)
				static REL::Relocation<void**>   scene{ REL::ID(2712479) };   // the ShadowSceneNode
				if (*scene) {
					remove(*scene, &a_scene);  // the scene takes a reference of its own while it removes it
				} else {
					how += "; there was no scene to take it out of";
				}
				a_scene->DecRefCount();
				a_scene = nullptr;
			}
			if (a_light) {
				if (const auto parent = a_light->parent) {
					parent->DetachChild(a_light.get());
				} else {
					how += "; the light wasn't on its node yet (the game hangs it there later, where it is used again next time)";
				}
				a_light.reset();
			}
			return how;
		}

		// build 188: the tail light goes out and its light is given back; build 206: when the ride or the power ends, no longer with the headlight
		void TailOff()
		{
			auto& t = S().tail;
			t.tried = false;
			t.shine = TailLight::kDark;
			if (!t.light && !t.scene && !t.shown) {
				return;
			}
			const auto how = TakeLight(t.light, t.scene);
			t.node.reset();
			if (t.shown) {
				t.shown->SetAppCulled(true);
				t.shown.reset();
			}
			REX::INFO("tail light: off, the brake light on {} times, {} of them with the headlight off{}", t.brakes, t.dark, how);
			t.brakes = t.dark = 0;
		}

		void LampOff(const char* a_why)
		{
			auto& l = S().lamp;
			l.want = -1;
			if (l.lit < 0 && !l.light && !l.scene && !l.shown) {
				return;
			}
			const auto how = TakeLight(l.light, l.scene);
			l.node.reset();
			if (l.shown) {
				l.shown->SetAppCulled(true);
				l.shown.reset();
			}
			REX::INFO("headlight: off ({}){}", a_why, how);
			l.lit = -1;
		}

		bool LampOn(std::size_t a_type)
		{
			auto&       l = S().lamp;
			const auto& kind = Headlight::kKinds[a_type];
			static const RE::BSFixedString name{ "MC_Headlight" };
			const auto  object = l.root->GetObjectByName(name);
			const auto  node = object ? object->IsNode() : nullptr;
			const auto  record = LampRecord(a_type);
			if (!node || !record) {
				REX::WARN("headlight: {} can't be lit: {}", kind.name, !node ? "no MC_Headlight in the mesh" : "its light record isn't there");
				return false;
			}
			RE::NiRefObject* scene = nullptr;
			const auto       light = MakeLight(record, node, scene);
			if (!light) {
				REX::WARN("headlight: the game made no light for {} ({:08X})", kind.name, record->GetFormID());
				return false;
			}
			l.light.reset(light);
			l.node.reset(node);
			l.scene = scene;
			const float radius = light->spec.r;  // where the game keeps a light's reach
			const float reach = Cfg().headlightReach;
			if (reach != 1.0f) {
				light->spec = { radius * reach, radius * reach, radius * reach };
			}
			if (const auto glow = l.glow[a_type]) {
				l.shown.reset(glow);
				glow->SetAppCulled(false);
			}
			l.lit = static_cast<int>(a_type);
			REX::INFO("headlight: on: {} (light {:08X}, '{}'), reach {:.0f}{}, {}, {}{}", kind.name, record->GetFormID(), light->name.c_str(), radius,
				reach != 1.0f ? std::format(" x{} = {:.0f}", reach, light->spec.r) : "", light->parent ? "on its node at once" : "the game hangs it on its node",
				scene ? "in the scene" : "NOT in the scene", l.glow[a_type] ? "" : "; no glow for it in the mesh");
			return true;
		}

		// Build 188: which of the two lenses glows, and how bright its light is. The brightness is the light's own dimmer, which the game moves
		// while a light is lit too (the jet pack's light, JetpackFX.nif, has a NiLightDimmerController).
		void ShowTail(TailLight::Shine a_shine)
		{
			auto& t = S().tail;
			if (t.shown) {
				t.shown->SetAppCulled(true);
				t.shown.reset();
			}
			if (a_shine != TailLight::kDark) {
				t.shown.reset(t.glow[a_shine - TailLight::kTail]);
				t.shown->SetAppCulled(false);
			}
			if (t.light) {
				t.light->dimmer = TailLight::kBright[a_shine];
			}
			t.shine = a_shine;
			t.brakes += a_shine == TailLight::kBrake ? 1 : 0;
		}

		// Lit with the headlight, and brighter for the brake, which needs no headlight (build 206). The game's light is made the first time either is
		// wanted in a ride and kept until the ride or the power ends: dark in between, not made anew for every touch of the brake.
		void UpdateTail(bool a_power)
		{
			auto& s = S();
			auto& t = s.tail;
			const bool pressed = t.brake.Update(a_power ? (s.lastHandBrake ? 1.0f : s.lastBrake) : 0.0f);
			if (!a_power || !t.found || !Fenders::On(Fenders::shown, Fenders::kRear)) {  // build 224: it sits on the rear fender
				TailOff();
				return;
			}
			const auto want = TailLight::Wanted(a_power, s.lamp.lit >= 0, pressed);
			if (want == t.shine) {
				return;
			}
			const bool made = !std::exchange(t.tried, true);
			if (made) {
				const auto object = s.lamp.root->GetObjectByName(RE::BSFixedString(TailLight::kNode));
				const auto node = object ? object->IsNode() : nullptr;
				const auto form = RE::TESForm::GetFormByID(TailLight::kLight);
				const auto record = form && form->GetFormType() == RE::ENUM_FORM_ID::kLIGH ? form : nullptr;
				const auto light = node && record ? MakeLight(record, node, t.scene) : nullptr;
				if (light) {
					t.light.reset(light);
					t.node.reset(node);
					light->diff = { TailLight::kColour[0], TailLight::kColour[1], TailLight::kColour[2] };
					REX::INFO("tail light: on{} (light {:08X}), reach {:.0f}, {}, {}", want == TailLight::kBrake ? " for the brake" : "", TailLight::kLight, light->spec.r,
						light->parent ? "on its node at once" : "the game hangs it on its node", t.scene ? "in the scene" : "NOT in the scene");
				} else {
					REX::WARN("tail light: only the lens glows, there is no light: {}", !record ? "its light record isn't there" : !node ? "its place isn't in the mesh" : "the game made none");
				}
			}
			t.dark += want == TailLight::kBrake && s.lamp.lit < 0 ? 1 : 0;
			ShowTail(want);
		}

		void UpdateHeadlight(RE::TESObjectREFR* a_ref)
		{
			auto&      s = S();
			auto&      l = s.lamp;
			const auto root = a_ref ? a_ref->Get3D() : nullptr;
			if (root != l.root) {
				TailOff();
				if (l.lit >= 0) {
					LampOff(root ? "the bike's 3D changed" : "the bike's 3D is gone");
				}
				l.want = -1;
				l.root = root;
				l.found = false;
				std::ranges::fill(l.glow, nullptr);
				s.tail.found = false;
				std::ranges::fill(s.tail.glow, nullptr);
				if (root) {
					for (std::size_t i = 0; i < std::size(TailLight::kGlow); ++i) {
						s.tail.glow[i] = root->GetObjectByName(RE::BSFixedString(TailLight::kGlow[i]));
					}
					s.tail.found = s.tail.glow[0] && s.tail.glow[1];
					REX::INFO("tail light: {}", s.tail.found ? "its lens is in the bike mesh" : "no lens in the bike mesh (old mesh)");
					static const RE::BSFixedString name{ "MC_Headlight" };
					const auto                     node = root->GetObjectByName(name);
					l.found = node && node->IsNode();
					int glows = 0;
					for (std::size_t i = 0; i < Headlight::kTypes; ++i) {
						l.glow[i] = root->GetObjectByName(RE::BSFixedString(Headlight::kKinds[i].glow));
						glows += l.glow[i] ? 1 : 0;
					}
					REX::INFO("headlight: {}", l.found ? std::format("the lamp is in the bike mesh, with {} of {} glows", glows, static_cast<std::size_t>(Headlight::kTypes)) :
					                                     std::string("no lamp in the bike mesh (old mesh)"));
				}
			}
			if (!root || !l.found) {
				return;
			}
			const bool power = !Cfg().coreEnabled || (s.core.present && s.core.charge > 0.0f);
			const int  want = s.riding && Headlight::on && power ? static_cast<int>(Headlight::Lit()) : -1;
			if (want != l.want) {
				if (l.lit >= 0) {
					LampOff(want >= 0 ? "another type" : !s.riding ? "she isn't riding" : !Headlight::on ? "switched off" : "no power");
				}
				l.want = want;
				if (want >= 0) {
					LampOn(static_cast<std::size_t>(want));
				}
			}
			UpdateTail(s.riding && power);
			// only noticed, not undone: the game switched build 73's smoke points on by itself; if it does that to a glow, it's to be looked into
			for (int i = 0; i < static_cast<int>(Headlight::kTypes); ++i) {
				if (i != l.lit && l.glow[i] && !l.glow[i]->GetAppCulled() && l.shownByGame < 5) {
					++l.shownByGame;
					REX::WARN("headlight: the {} glow is showing, but that light isn't lit (left as it is)", Headlight::kKinds[i].name);
				}
			}
		}

		// ------------------------------------------------------------------ the flame out of the tail (build 189, Flame.h)

		void FlameLightOff()
		{
			auto& f = S().jet;
			if (f.light || f.scene) {
				const auto how = TakeLight(f.light, f.scene);
				if (!how.empty() && f.lines < 200) {
					++f.lines;
					REX::INFO("flame: its light given back{}", how);
				}
			}
			f.node.reset();
			f.dark = 0.0f;
		}

		void FlameLowSoundOff(std::uint16_t a_fadeMs)
		{
			auto& f = S().jet;
			if (f.lowOn) {
				f.low.FadeOutAndRelease(a_fadeMs);
			}
			f.lowOn = false;
			f.follow = nullptr;
			f.lowDown = -1;
		}

		// nothing of it left: before a load or a new game
		void FlameOff(const char* a_why)
		{
			auto& f = S().jet;
			if (f.shown || f.light || f.lowOn) {
				REX::INFO("flame: off ({})", a_why);
			}
			if (f.shown) {
				f.shown->SetAppCulled(true);
				f.shown.reset();
			}
			FlameLightOff();
			FlameLowSoundOff(0);
			for (auto& b : f.blip) {
				if (b.on) {
					b.h.FadeOutAndRelease(0);
					b.on = false;
				}
			}
			f.burner = {};
			f.picture = {};
			f.looking = false;
			f.lowSince = -1.0;
			f.root = nullptr;  // looked up again
			f.found = false;
		}

		// one of its sounds on the bike's model; a_down: how much it is turned down, hundredths of a dB
		bool StartFlameSound(RE::BSSoundHandle& a_h, std::uint32_t a_record, int a_down, float a_speed)
		{
			auto&      f = S().jet;
			const auto& cfg = Cfg();
			const auto dh = RE::TESDataHandler::GetSingleton();
			const auto form = dh ? dh->LookupForm<RE::BGSSoundDescriptorForm>(a_record, cfg.soundPlugin) : nullptr;
			const auto am = RE::BSAudioManager::GetSingleton();
			if (!form || !am) {
				f.soundFailed = true;
				REX::WARN("flame: sound {:06X} in {} not found (or no audio manager); the flame makes no sound", a_record, cfg.soundPlugin);
				return false;
			}
			a_h = RE::BSSoundHandle{};
			if (!am->GetSoundHandle(a_h, static_cast<RE::BSISoundDescriptor*>(form), 0.0f, static_cast<std::uint32_t>(cfg.soundFlags))) {
				return false;
			}
			a_h.SetObjectToFollow(f.root);
			a_h.SetStaticAttenuation(static_cast<std::uint16_t>(std::clamp(a_down + cfg.soundAttenuation - Flame::kEngineDown, 0, Flame::kSilent)));
			a_h.SetFrequency(a_speed);
			return a_h.Play();
		}

		void UpdateFlameSound(float a_dt)
		{
			auto&       f = S().jet;
			const auto& cfg = Cfg();
			for (auto& b : f.blip) {
				if (b.on && (b.left -= a_dt) <= 0.0f) {
					b.h.FadeOutAndRelease(b.fadeMs);
					b.on = false;
				}
			}
			if (!cfg.soundEnabled || f.soundFailed) {
				FlameLowSoundOff(0);
				return;
			}
			if (f.burner.popped >= 0) {
				const auto start = [&](std::uint32_t a_record, int a_down, float a_speed, float a_sec, std::uint16_t a_fadeMs) {
					const auto b = std::ranges::find_if(f.blip, [](const auto& a_b) { return !a_b.on; });
					if (b == std::end(f.blip)) {
						return;
					}
					const float speed = a_speed * (0.94f + 0.12f * Smoke::Draw());
					if (StartFlameSound(b->h, a_record, a_down + f.burner.quieter, speed)) {
						b->on = true;
						b->left = a_sec;
						b->fadeMs = a_fadeMs;
					}
				};
				const int bang = std::min(static_cast<int>(Smoke::Draw() * 3.0f), 2);
				start(Flame::kJetSound, Flame::kJetDown, Flame::kJetSpeed, Flame::kJetSec, Flame::kJetFadeMs);
				start(Flame::kBangSound + bang, Flame::kBangDown[bang], 1.0f, Flame::kBangSec, Flame::kBangFadeMs);
			}
			// the low flame's
			if (f.lowOn && f.follow != f.root) {
				if (f.follow) {
					FlameLowSoundOff(0);  // the bike's model changed under it: the game stopped it with the old one; started again below
				} else {                  // let go of before the plugin re-made the bike: the same sound goes on
					f.low.SetObjectToFollow(f.root);
					f.follow = f.root;
				}
			}
			const int down = Flame::LowDown(f.burner.low);
			if (down >= Flame::kSilent) {
				FlameLowSoundOff(Flame::kLowFadeMs);
			} else if (!f.lowOn) {
				if (StartFlameSound(f.low, Flame::kLowSound, down, 1.0f)) {
					f.lowOn = true;
					f.follow = f.root;
					f.lowDown = down;
				}
			} else if (std::abs(down - f.lowDown) >= 20) {
				f.lowDown = down;
				f.low.SetStaticAttenuation(static_cast<std::uint16_t>(std::clamp(down + cfg.soundAttenuation - Flame::kEngineDown, 0, Flame::kSilent)));
			}
		}

		// Its light: asked for when the flame is first seen, dimmer and brighter with it (the game's own dimmer, as the tail light's), and given back
		// after a while without a flame, so that a row of pops doesn't make one each.
		// Build 193: with the bike only looked at, parked, nothing places its parts each frame as on a ride: the light, which the game hangs there a moment after
		// it is asked for, is put where its node is.
		void UpdateFlameLight(float a_dt, std::size_t a_color, bool a_looking)
		{
			auto&       f = S().jet;
			const float want = f.picture.light * Flame::kBright;
			if (!f.light) {
				if (want <= 0.0f || f.noLight) {
					return;
				}
				const auto object = f.root->GetObjectByName(RE::BSFixedString(Flame::kLightNode));
				const auto node = object ? object->IsNode() : nullptr;
				const auto form = RE::TESForm::GetFormByID(Flame::kLight);
				const auto record = form && form->GetFormType() == RE::ENUM_FORM_ID::kLIGH ? form : nullptr;
				const auto light = node && record ? MakeLight(record, node, f.scene) : nullptr;
				if (!light) {
					f.noLight = true;
					REX::WARN("flame: it gives no light: {}", !record ? "its light record isn't there" : !node ? "its place isn't in the mesh" : "the game made none");
					return;
				}
				f.light.reset(light);
				f.node.reset(node);
				if (++f.lights <= 3) {
					REX::INFO("flame: its light made ({:08X}), reach {:.0f}, {}, {}", Flame::kLight, light->spec.r, light->parent ? "on its node at once" : "the game hangs it on its node",
						f.scene ? "in the scene" : "NOT in the scene");
				}
			}
			if (a_looking && f.light->parent) {
				PropagateWorld(f.light.get(), f.light->parent->world, Cfg().renderTranspose);
			}
			const auto& colour = Flame::kKinds[a_color].light[f.picture.orange];
			f.light->diff = { colour[0], colour[1], colour[2] };
			f.light->dimmer = want;
			f.dark = want > 0.0f ? 0.0f : f.dark + a_dt;
			if (f.dark > Flame::kLightSec) {
				FlameLightOff();
			}
		}

		// after the bike has been placed for this frame, with this frame's throttle
		void UpdateFlame(RE::TESObjectREFR* a_ref, float a_dt, double a_now)
		{
			auto&      s = S();
			auto&      f = s.jet;
			const auto root = a_ref ? a_ref->Get3D() : nullptr;
			if (root != f.root) {
				if (f.shown) {
					f.shown->SetAppCulled(true);
					f.shown.reset();
				}
				FlameLightOff();
				f.noLight = false;
				f.root = root;
				f.found = false;
				int       n = 0;
				const int all = static_cast<int>(Flame::kColors) * Flame::kShapes;
				for (std::size_t c = 0; c < Flame::kColors; ++c) {
					for (int i = 0; i < Flame::kShapes; ++i) {
						f.piece[c][i] = root ? root->GetObjectByName(RE::BSFixedString(Flame::PieceName(c, i).c_str())) : nullptr;
						if (f.piece[c][i]) {
							++n;
							f.piece[c][i]->SetAppCulled(true);  // hidden in the file; a model kept through a load may be shown one
						}
					}
				}
				if (root) {
					f.found = n == all;
					REX::INFO("flame: {} of {} pieces found in the bike mesh{}; its color is {}", n, all, f.found ? "" : " (old mesh: no flame)", Flame::kKinds[Flame::fitted].name);
				}
			}
			if (!root || !f.found) {
				FlameLowSoundOff(0);
				return;
			}
			const auto&   body = s.vehicle.State();
			Flame::Engine engine;
			engine.on = s.riding && EngineRunning() && s.engineWater.engine.water <= 0.0f && Holotape::ExhaustFlame();
			engine.throttle = s.lastThrottle;
			engine.kmh = std::max(0.0f, VMath::Dot(body.vel, body.rot.ToMat3().Col(1))) * 3.6f * 70.0f / std::max(Cfg().maxSpeedKmh, 1.0f);
			engine.burnout = s.vehicle.Burnout();
			const float pull = f.burner.pull;
			// build 193: the colour looked at in the Modify screen's list, burning at the parked bike
			const int  look = s.riding ? -1 : ModifyMenu::FlameLookedAt();
			const auto color = look >= 0 && look < static_cast<int>(Flame::kColors) ? static_cast<std::size_t>(look) : Flame::fitted.load();
			if (look >= 0) {
				f.burner.Look(look, a_dt);
				if (f.burner.popped >= 0 && f.lines < 200) {
					++f.lines;
					REX::INFO("flame: {} looked at in the list", Flame::kKinds[color].name);
				}
			} else {
				if (f.looking) {
					f.picture = {};  // out at once, also in the middle of a pop
				}
				f.burner.Step(engine, a_dt, Smoke::Draw);
			}
			if (look < 0 && f.burner.popped >= 0) {
				s.noise.pop = true;  // build 211
				s.shake.shaker.Begin(Rumble::kPop, Flame::kStrength[std::min<std::size_t>(f.burner.popped, std::size(Flame::kStrength) - 1)]);  // build 198
			}
			f.looking = look >= 0;
			f.picture.Step(f.burner, a_dt, Smoke::Draw);

			if (look < 0 && f.lines < 200) {
				if (f.burner.first && f.burner.why != Flame::Burner::kLetGo) {  // build 189d
					++f.lines;
					REX::INFO("flame: {} after {:.1f} s: {} pop{}, {} small one{} during it", f.burner.why == Flame::Burner::kLaunch ? "took off from a burnout" : "the throttle let go in a burnout",
						f.burner.burn, f.burner.row, f.burner.row > 1 ? "s" : "", f.burner.strained, f.burner.strained == 1 ? "" : "s");
				} else if (f.burner.first || f.burner.none) {
					++f.lines;
					REX::INFO("flame: the throttle let go at {:.0f} km/h{}: {}", engine.kmh, f.burner.none ? std::format(" after {:.1f} s", pull) : std::string(),
						f.burner.none ? std::string("no pop this time") : std::format("{} pop{}", f.burner.row, f.burner.row > 1 ? "s" : ""));
				}
				if (f.burner.low > 0.0f) {
					f.lowMost = std::max(f.lowMost, f.burner.low);
					f.lowKmh = std::max(f.lowKmh, engine.kmh);
				}
				if (f.burner.low > 0.0f && f.lowSince < 0.0) {
					f.lowSince = a_now;
					REX::INFO("flame: the low flame, at {:.0f} km/h", engine.kmh);
				} else if (f.burner.low <= 0.0f && f.lowSince >= 0.0) {
					++f.lines;
					REX::INFO("flame: the low flame out after {:.1f} s, at most {:.0f} % of it, up to {:.0f} km/h, out at {:.0f}", a_now - f.lowSince, 100.0f * f.lowMost, f.lowKmh, engine.kmh);
					f.lowSince = -1.0;
					f.lowMost = f.lowKmh = 0.0f;
				}
			}

			// what is shown, and how it is turned
			auto&      p = f.picture;
			const auto piece = p.shape == Flame::kNone ? nullptr : f.piece[color][p.shape];
			if (piece != f.shown.get()) {
				if (f.shown) {
					f.shown->SetAppCulled(true);
				}
				f.shown.reset(piece);
				f.turn = -1.0f;  // the new one hasn't been put yet
			}
			if (piece && piece->parent) {
				if (f.turn != p.turn) {
					f.turn = p.turn;
					piece->local.rotate = StoredLocal(Quat::AxisAngle({ 0.0f, 1.0f, 0.0f }, p.turn).ToMat3());
				}
				PropagateWorld(piece, piece->parent->world, Cfg().renderTranspose);  // as the wheels: the bike was placed before this
				if (piece->GetAppCulled()) {
					piece->SetAppCulled(false);
				}
			}
			// only noticed, not undone, as with the headlight's glows
			for (std::size_t c = 0; c < Flame::kColors; ++c) {
				for (int i = 0; i < Flame::kShapes; ++i) {
					if (f.piece[c][i] != piece && !f.piece[c][i]->GetAppCulled() && f.shownByGame < 5) {
						++f.shownByGame;
						REX::WARN("flame: the piece {} is showing, but not by the plugin (left as it is)", Flame::PieceName(c, i));
					}
				}
			}
			UpdateFlameLight(a_dt, color, look >= 0);
			UpdateFlameSound(a_dt);
		}

		// Only read, and only with [Debug] TestTools: what everybody around does, whenever it changes: calm, looking (the game's "alerted", CD02E0) or fighting, and whom they
		// are after. Build 211: the hostile ones, while the engine makes a noise. Build 212: also settlers, companions and all others, and once a second whether she rides or not
		// (Arli's settlers ran out of Starlight as the bike came back, and nothing in the log said after whom).
		void WatchListeners(double a_now)
		{
			auto& n = S().noise;
			if (!Cfg().testTools || a_now - n.watched < 1.0 || n.who >= 400) {
				return;
			}
			n.watched = a_now;
			const auto her = Player();
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!her || !lists) {
				return;
			}
			using alerted_t = bool (*)(RE::Actor*);
			static REL::Relocation<alerted_t> alerted{ REL::ID(2231081) };
			static const auto                 with = RE::TESForm::GetFormByID<RE::TESFaction>(0x00023C01);      // CurrentCompanionFaction
			static const auto                 settlers = RE::TESForm::GetFormByID<RE::TESFaction>(0x000337F3);  // WorkshopNPCFaction
			constexpr const char*             kMoods[]{ "calm", "looking", "fighting" };
			const auto&                       at = her->data.location;
			for (const auto& handle : lists->highActorHandles) {
				const auto who = handle.get();
				if (!who || who.get() == her || !who->currentProcess || !who->Get3D() || who->IsDead(false)) {
					continue;
				}
				const float away = at.GetDistance(who->data.location) / kUnitsPerMetre;
				const bool  hostile = who->GetHostileToActor(her);
				if (away > 150.0f) {
					continue;
				}
				const int  mood = alerted(who.get()) ? 1 : who->IsInCombat() ? 2 : 0;
				const RE::NiPointer<RE::Actor> target = mood ? who->currentCombatTarget.get() : RE::NiPointer<RE::Actor>();
				const auto id = who->GetFormID();
				const auto after = target ? target->GetFormID() : 0u;
				const auto known = n.mood.find(id);
				const bool fresh = known == n.mood.end();
				if (fresh ? !mood && (!hostile || away > 80.0f) : known->second == std::pair{ mood, after }) {
					continue;  // the calm ones are only named when they are hostile and near
				}
				++n.who;
				REX::INFO("around: {} ({:08X}, {}), {:.0f} m away, is {}{}{}; {}, the engine's noise {}", NameOf(who.get()), id,
					hostile ? "hostile" : with && who->IsInFaction(with) ? "a companion" : settlers && who->IsInFaction(settlers) ? "a settler" : "not hostile", away, kMoods[mood],
					!target ? std::string() : target.get() == her ? std::string(", after her") : std::format(", after {} ({:08X}, {:.0f} m from her)", NameOf(target.get()), after, at.GetDistance(target->data.location) / kUnitsPerMetre),
					fresh ? "" : std::format(", was {}", kMoods[known->second.first]), S().riding ? "riding" : "on foot", n.last ? std::to_string(n.last) : std::string("off"));
				n.mood[id] = { mood, after };
			}
		}

		// Build 211: the engine's noise (EngineNoise.h) for those hostile to her, made the game's own way: AIProcess::SetActorsDetectionEvent, as for a reload, the
		// can chimes and Papyrus' CreateDetectionEvent. It writes the one noise her process keeps (strength, place, time, whose it is) over the one before and the
		// game lets go of it 2.5 s later, so nothing is left to take back. Its place is the bike's body, 0.76 m over the ground: a listener's line of sight is a ray to there,
		// and what it meets there may only be herself, hence her as the thing that made it.
		void UpdateNoise(float a_dt)
		{
			auto&               s = S();
			auto&               n = s.noise;
			EngineNoise::Engine engine;
			engine.on = s.riding && EngineRunning();
			engine.throttle = s.lastThrottle;
			engine.kmh = s.vehicle.SpeedMS() * 3.6f;
			engine.burnout = s.vehicle.Burnout();
			engine.pop = n.pop;
			engine.muffled = Mods::Works(Mods::kMuffledExhaust);  // build 227
			n.pop = false;
			const int  strength = n.maker.Step(engine, a_dt);
			const auto her = Player();
			if (!engine.on && n.last) {
				if (n.lines < 60) {
					++n.lines;
					REX::INFO("engine noise: over ({}); made {} times idling, {} riding, {} flat out", !s.riding ? "the ride is over" : "the engine is off", n.made[0], n.made[1], n.made[2]);
				}
				n.last = 0;
				std::fill(std::begin(n.made), std::end(n.made), 0);
			}
			if (!strength || !her || !her->currentProcess) {
				return;
			}
			const auto at = ToGame(s.vehicle.RenderPosition());
			her->currentProcess->SetActorsDetectionEvent(her, at, strength, her);
			if (!n.last && n.lines < 60) {
				++n.lines;
				REX::INFO("engine noise: enemies hear it now, {} to begin with", strength);
			}
			n.last = strength;
			++n.made[strength == EngineNoise::kIdling || strength == EngineNoise::kMuffledIdling ? 0 : strength == EngineNoise::kRiding || strength == EngineNoise::kMuffledRiding ? 1 : 2];
		}

		// Build 198: the shakes of this frame (Rumble.h) given to the game's own rumble manager, for every kind of rumble in the game: 166DAB0 puts one on its list (a
		// motor, how strong, how many seconds; locked, any thread may), and once a frame 166E110 sends the strongest of all on it to the controller and counts them
		// down. Each of ours lasts hardly longer than a frame and is given anew while it goes on, so whatever ends the ride, a menu or a load, there is nothing to
		// switch off. The game's own setting for vibration switches these off with all the others.
		void UpdateRumble(float a_dt, int a_steps)
		{
			auto&        s = S();
			auto&        k = s.shake;
			Rumble::Ride ride;
			ride.strength = Holotape::ControllerRumble();
			ride.on = s.riding && k.pad && ride.strength > 0.0f && Platform::GameHasFocus();
			ride.engine = s.riding && EngineRunning();
			ride.ground = s.vehicle.WheelsInContact() > 0;
			ride.kmh = s.vehicle.SpeedMS() * 3.6f;
			ride.spin = std::max(s.vehicle.WheelSpin(), std::min(s.vehicle.SpeedMS(), Rumble::kLockedSpin) * s.vehicle.RearLocked());  // build 202: a locked tyre buzzes too, weaker
			ride.burnout = s.vehicle.Burnout();
			ride.wheel[0] = s.vehicle.WheelCompression(0);
			ride.wheel[1] = s.vehicle.WheelCompression(1);
			ride.stepped = static_cast<float>(a_steps) / std::max(Cfg().substepHz, 1.0f);
			if (ride.on != k.on) {
				k.on = ride.on;
				if (k.lines < 60) {
					++k.lines;
					if (ride.on) {
						const auto game = RE::GetINISetting("bGamePadRumble:Controls");
						REX::INFO("rumble: on ({}), the controller is what she is ridden with; the game's own vibration setting: {}", ride.strength < Rumble::kNormal ? "low" : "normal", !game ? "not found" : game->GetBinary() ? "on" : "off, so nothing is felt");
					} else {
						std::string what;
						for (int i = 0; i < Rumble::kMoments; ++i) {
							if (const int n = k.shaker.count[i]) {
								what += std::format("{}{} {}", what.empty() ? "" : ", ", Rumble::kNames[i], n);
							}
						}
						REX::INFO("rumble: off ({}); this time: {}; at most {:.0f} % the big motor, {:.0f} % the small one", !s.riding ? "the ride is over" : ride.strength <= 0.0f ? "the tape" : !k.pad ? "ridden with the keyboard now" : "the game isn't in front",
							what.empty() ? "nothing" : what, 100.0f * k.shaker.most.big, 100.0f * k.shaker.most.small);
					}
				}
			}
			const auto level = k.shaker.Step(ride, a_dt);
			if (a_dt <= 0.0f || (level.big <= 0.0f && level.small <= 0.0f)) {
				return;
			}
			using shake_t = void (*)(std::int32_t, float, float);
			static REL::Relocation<shake_t> shake{ REL::ID(2268318) };
			const float seconds = std::max(0.03f, 1.5f * a_dt);
			if (level.big > 0.0f) {
				shake(0, level.big, seconds);
			}
			if (level.small > 0.0f) {
				shake(1, level.small, seconds);
			}
		}

		// hold the Pip-Boy button while riding (the player's own key for it since build 152, and button since 191): the headlight's switch, like the Pip-Boy
		// light's. Held as long as the game wants it held for its own light. Since build 105 a tap opens the Pip-Boy; the game's own
		// light is switched off while riding (BlockPipboy), so a hold is only this.
		float HoldTime()
		{
			static const float t = [] {
				const REL::Relocation<float*> game{ REL::ID(2665146) };  // what PipboyHandler (1077010) compares the button's held time with
				const float                   v = *game;
				REX::INFO("headlight: the switch is held {:.2f} s, as the Pip-Boy button for its light", v);
				return std::isfinite(v) ? std::clamp(v, 0.1f, 2.0f) : 0.3f;
			}();
			return t;
		}

		void SwitchHeadlight(bool a_keysAllowed, double a_now)
		{
			auto& s = S();
			auto& l = s.lamp;
			if (!s.riding) {
				l.armed = false;  // the button that is down as she gets on has to be let go first
				l.heldSince = -1.0;
				return;
			}
			const bool held = a_keysAllowed && (GameKeys::Down(GameKeys::kPipboy) || GameKeys::PadDown(GameKeys::Pad(), GameKeys::kPipboy));
			if (!held) {
				l.armed = true;
				l.heldSince = -1.0;
			} else if (l.armed) {
				if (l.heldSince < 0.0) {
					l.heldSince = a_now;
				} else if (a_now - l.heldSince >= HoldTime()) {
					l.armed = false;
					l.heldSince = -1.0;
					Headlight::on = !Headlight::on;
					Tips::teller.Known(Tips::kHeadlight);  // build 154: she knows
					PlayOneShot(Headlight::on ? 0x0001EA77 : 0x0001EA78);  // UIPipBoyLightOn, UIPipBoyLightOff
					const bool power = !Cfg().coreEnabled || (s.core.present && s.core.charge > 0.0f);
					REX::INFO("headlight: switched {}{}", Headlight::on ? "on" : "off", Headlight::on && !power ? " (no power: it lights when a core with charge is in)" : "");
				}
			}
		}

		// ------------------------------------------------------------------ parts and paint (build 40, phase 2)
		// The bike's look is the material file (BGSM) on each of its shapes. The mesh has one shape per changeable part and
		// carries the old, rusty one on all of them. To change a part, another file is read and put on its shape with the
		// game's own two steps: they are what the game does to every shape it loads (2171420), and what F4SE's
		// ApplyMaterialSwap does during play. It is done once for every new 3D and once per change. Nothing of it is
		// written to the save: 3D never is.
		//
		// Build 41: a shape that has been drawn before has its drawing commands ready-made, with the addresses of its
		// textures in them. The game makes new ones only when the shape's state says so, and a new material sets that only
		// if one of its settings differs. Old and pre-war differ in their textures alone, so in build 40 the bike went on
		// being drawn with the old ones. So the ready-made commands are thrown away first, with the game's own function
		// for it (2169580: main picture, shadows and depth, under its lock), in the order the game's face editor does it
		// on her face (6F4130). Build 41 meant this to be on the main thread before the drawing (F4SE's tasks, build 40, run on
		// the game's helper threads), but the player's update, where Frame runs, is itself on another thread while the main
		// thread draws (CRASHES.md crash 3).
		//
		// Build 88: 2169580 throws away the sun's shadow commands of two bands only; see ThrowAwayThirdShadowBand.
		//
		// Build 90: the look is put on by the game's main thread right after the frame's drawing, when it has waited for the job
		// threads (AfterFrameWaitHook; CRASHES.md crash 3, "Where in the frame a look change is safe"): nothing draws then, so
		// no drawing can make commands from the old material between the throw-away and the new one, nor read commands the
		// throw-away has just freed. And in the order the game's own look changes use (60E240, A3E7F0): the new material
		// first, the old commands thrown away after. (Researched again for build 91: the player's update comes after the world is
		// drawn, while the main thread finishes the frame; CRASHES.md, "Where the player's update sits in the frame".)
		//
		// Build 91: the first-person handlebar copy's look too, when the fork's changes while the copy hangs (Handlebar1st::FollowFork).
		namespace BikeMesh
		{
			using namespace BikeLook;

			// (the trim has its own shapes since build 43, because a shape can mirror only one picture)
			// the mesh's shapes (tools\nifsplit\split_parts.py)
			constexpr std::pair<const char*, Part> kShapes[]{
				{ "MC_BodyPanels", kPanels }, { "MC_ForkLowerPanels", kPanels },
				{ "MC_BodyTrim", kTrim }, { "MC_ForkLowerTrim", kTrim },
				{ "MC_BodyEngine", kEngine }, { "MC_BodyFrame", kFrame },
				{ "MC_ForkShape", kFork }, { "MC_ForkLowerShape", kFork },
				{ "MC_FrontWheelShape", kWheels }, { "MC_RearWheelShape", kWheels },
				{ "MC_RearFender", kPanels }, { "MC_FrontLampMount", kFork }, { "MC_AxleEnds", kWheels },  // build 224 (tools\nifsplit\add_fenders.py)
				{ "MC_StandShape", kFrame },  // build 234 (add_stand.py)
			};
			// build 224: what is seen with the rear or the front fender on, and what without it (hidden in the mesh)
			struct WithFender
			{
				const char*    name;
				Fenders::Which which;
				bool           with;
			};
			constexpr WithFender kFenderShapes[]{ { "MC_RearFender", Fenders::kRear, true }, { "MC_AxleEnds", Fenders::kRear, false }, { "MC_ForkLowerPanels", Fenders::kFront, true },
				{ "MC_ForkLowerTrim", Fenders::kFront, true }, { "MC_FrontLampMount", Fenders::kFront, true } };
			// build 150: the thin pieces on tank and tail for a paint's lettering, one shape, hidden in the mesh (tools\nifsplit\add_decals.py)
			constexpr const char* kLetteringShape = "MC_BodyDecals";
			// build 185: the saddlebags' shapes, hidden in the mesh too (tools\nifsplit\add_bags.py), and their places in Files
			constexpr std::pair<const char*, std::size_t> kBagShapes[]{ { "MC_BagsBody", kBagsBody }, { "MC_BagsStraps", kBagsStraps }, { "MC_BagsSteel", kBagsSteel } };

			// what each part has to wear: its finish, clean or weathered (build 137, the tape's setting), or the wrecked look once it's broken (build 70).
			// UpdateLook asks every frame and puts on what has changed, so the setting needs nothing else.
			Files FilesOf(const Look& a_look)
			{
				Files      out{};
				const bool weathered = Holotape::Weathered();
				for (std::size_t i = 0; i < kParts; ++i) {
					out[i] = BikeWear::Wrecked(i, shownModels) ? kWreckFile : FileOf(i, a_look[i], weathered);
				}
				out[kLettering] = BikeWear::Wrecked(kPanels, shownModels) ? nullptr : LetteringOf(a_look[kPanels], weathered);  // build 150
				// build 185: the saddlebags look the same clean or weathered, and so does the steel that holds them (build 186)
				const auto& bags = Bags::kPairs[Bags::shown];
				out[kBagsBody] = bags.body;
				out[kBagsStraps] = bags.straps;
				out[kBagsSteel] = bags.body ? Bags::kHolder : nullptr;
				out[kFenders] = Fenders::kNames[Fenders::shown];  // build 224
				return out;
			}

			// "Red/0 Old/0 ...", the parts in order, for the log
			std::string Name(const Look& a_look)
			{
				std::string out;
				for (std::size_t i = 0; i < a_look.size(); ++i) {
					out += std::format("{}{}/{}", i ? " " : "", FinishesOf(i)[a_look[i].finish].name, a_look[i].shine);
				}
				return out;
			}

			// "panels B of AB, engine A of A, ...", for the log (build 222)
			std::string Strengths()
			{
				std::string out;
				const auto  now = models.load();
				for (std::size_t i = 0; i < kParts; ++i) {
					if (HasModels(i)) {
						out += std::format("{}{} {} of ", out.empty() ? "" : ", ", BikeWear::kNames[i], kModelNames[now[i]]);
						for (std::size_t m = 0; m < kModels; ++m) {
							out += Owned(i, m) ? kModelNames[m] : "";
						}
						for (std::uint8_t m = 1; m < Mods::kMods; ++m) {  // build 227
							if (Mods::kKinds[m].part == i && Mods::Hers(m)) {
								out += std::format(" {}{}", Mods::On(i) == m ? "with " : "has ", Mods::kKinds[m].name);
							}
						}
					}
				}
				return out;
			}

			// the name of the colour texture a shape's material has now, for the log
			std::string_view Wears(const RE::BSGeometry* a_shape)
			{
				static_assert(offsetof(RE::BSLightingShaderMaterialBase, diffuseTexture) == 0x48);
				const auto prop = static_cast<const RE::BSShaderProperty*>(a_shape->properties[1].get());
				const auto mat = prop ? static_cast<const RE::BSLightingShaderMaterialBase*>(prop->material) : nullptr;
				return mat && mat->diffuseTexture ? mat->diffuseTexture->GetName() : std::string_view{ "nothing" };
			}

			// Build 88. The sun's shadow is drawn in up to three bands by distance (iDirShadowSplits; 3 in Arli's game). A lighting
			// shape keeps each band's ready-made shadow commands in its shader property at +0x90 + 8 x band, made by the property's
			// vfunc 0x160 (217B8F0, ID 2316434) only when that band's list is empty. For an alpha-tested material (all of the bike's)
			// they hold where its colour texture is kept. The game's throw-away (2169580, through vfunc 0x1F8 = 217C510) empties the
			// lists of bands 0 and 1 only, so after a look change the third band went on pointing at the old colour texture; once
			// nothing else used it, it was freed and the sun's shadow read freed memory: the crashes of builds 86 and 87 (CRASHES.md
			// crash 3). This empties the third band's list too, with the game's own function for a list (2168A90, ID 2316270), under
			// the lock 2169580 takes (+0x68, taken the same way), as the property's destructor (217C630) does. Only on a
			// BSLightingShaderProperty, whose layout that is. 1: it had commands, thrown away; 0: it had none; -1: not a lighting
			// shape, left alone. The game makes the band's commands again, from the new material, the next time it draws the shape.
			int ThrowAwayThirdShadowBand(RE::BSShaderProperty* a_prop)
			{
				using free_t = void (*)(void**);
				static REL::Relocation<std::uintptr_t> lightingVtable{ RE::VTABLE::BSLightingShaderProperty[0] };
				static REL::Relocation<free_t>         freeList{ REL::ID(2316270) };
				if (!a_prop || *reinterpret_cast<const std::uintptr_t*>(a_prop) != lightingVtable.address()) {
					return -1;
				}
				const auto            base = reinterpret_cast<std::byte*>(a_prop);
				std::atomic_ref<std::uint32_t> lock(*reinterpret_cast<std::uint32_t*>(base + 0x68));
				auto* const           band = reinterpret_cast<void**>(base + 0xA0);
				for (std::uint32_t tries = 0;;) {
					std::uint32_t unlocked = 0;
					if (lock.compare_exchange_strong(unlocked, 1)) {
						break;
					}
					if (tries < 10000) {  // as 2169580: Sleep(0) 10000 times, then Sleep(1)
						++tries;
						std::this_thread::yield();
					} else {
						std::this_thread::sleep_for(std::chrono::milliseconds(1));
					}
				}
				const bool had = *band != nullptr;
				freeList(band);
				lock.store(0);
				return had ? 1 : 0;
			}

			// puts a material file on one shape; false if the file can't be read. a_thirdBand: what ThrowAwayThirdShadowBand said.
			bool PutOn(RE::BSGeometry* a_shape, const char* a_file, int* a_thirdBand = nullptr)
			{
				using make_t = void* (*)(void*);
				using load_t = std::int32_t (*)(const char*, void*, std::uint32_t);
				using apply_t = void (*)(void*, RE::BSGeometry*, bool);
				using clear_t = void (*)(void*);
				using undraw_t = void (*)(RE::BSShaderProperty*);
				static REL::Relocation<make_t>  make{ REL::ID(2316334) };   // BSShaderData's constructor
				static REL::Relocation<load_t>  load{ REL::ID(2274963) };   // LoadMaterialFile: 0 = read
				static REL::Relocation<apply_t> apply{ REL::ID(2316352) };  // BSShaderData::ApplyMaterialData
				static REL::Relocation<clear_t> clear{ REL::ID(2203699) };  // BSShaderData's destructor
				static REL::Relocation<undraw_t> undraw{ REL::ID(2316284) };  // throws away a shape's ready-made drawing commands (the sun's shadow: two bands of three)
				// (the handlebar copy's look: put on as it is made, before it is drawn, and since build 91 with the bike's, Handlebar1st::FollowFork)
				alignas(16) std::byte           data[sizeof(RE::BSShaderData)];
				make(data);
				const bool read = load(a_file, data, 0) == 0;
				if (read) {
					apply(data, a_shape, false);  // build 90: first, as the game's own look changes do (it changes the shape's property in place)
					if (const auto prop = static_cast<RE::BSShaderProperty*>(a_shape->properties[1].get())) {
						undraw(prop);
						const int third = ThrowAwayThirdShadowBand(prop);  // build 88
						if (a_thirdBand) {
							*a_thirdBand = third;
						}
					}
				}
				clear(data);
				return read;
			}

			// The wrecked look's textures (8 MB) are only in memory while a part may break or is broken. They are asked for in the
			// background, before they're needed: read on the spot, a new paint held up the frame for up to 58 ms (build 69's log), one
			// that was there already for 5. The request is the one the game makes for its bullet holes (32EE30); what it gives back
			// keeps the texture until it is let go. If the part breaks before they have arrived, the game waits for them as before.
			void KeepWreckReady(bool a_wanted)
			{
				using ask_t = std::int32_t (*)(const char*, void**, bool, bool, std::uint32_t, std::uint32_t, bool, bool, bool);
				using release_t = void (*)(void*);
				static REL::Relocation<ask_t>     ask{ REL::ID(2274874) };  // file, what to hold, queue it, cube, level, priority, -, colour, may be reduced; 0 = there, 6 = coming
				static REL::Relocation<release_t> release{ REL::ID(2194790) };
				static constexpr std::pair<const char*, bool> files[]{ { "Roadworthy/MC_Wreck_d.dds", true }, { "Roadworthy/MC_Wreck_n.dds", false }, { "Roadworthy/MC_Wreck_s.dds", false },  // as in kWreckFile
					{ "Actors/Handy/HandyTorso_d.dds", true }, { "Actors/Handy/HandyTorso_n.dds", false }, { "Actors/Handy/HandyTorso_s.dds", false } };  // build 71: the bolts and links that fly off
				static std::array<void*, std::size(files)> held{};
				static bool                                wanted = false;
				if (a_wanted == wanted) {
					return;
				}
				wanted = a_wanted;
				std::string answers;
				for (std::size_t i = 0; i < held.size(); ++i) {
					if (wanted) {
						answers += std::format(" {}", ask(files[i].first, &held[i], true, false, 0, 0, false, files[i].second, true));
					} else {
						release(std::exchange(held[i], nullptr));
					}
				}
				REX::INFO("bike look: wrecked look {}{}", wanted ? "asked for, a part is under half or water gets into the engine:" : "let go, nothing is about to break", answers);
			}

			// Build 150: shows a paint's lettering, or hides it: its material file on the thin pieces, as on any other shape, then the game's own switch for
			// showing a shape. Once per change, like the rest of the look. What the pieces wore stays on them while they are hidden. For the log: what was done.
			// Build 185: the saddlebags' shapes too.
			std::string ShowOrHide(RE::NiAVObject* a_root, const char* a_shape, const char* a_file, int& a_problems)
			{
				const auto shape = a_root->GetObjectByName(RE::BSFixedString(a_shape));
				const auto geometry = shape ? shape->IsGeometry() : nullptr;
				if (!geometry) {
					++a_problems;
					REX::WARN("bike look: no shape {} in the mesh (an older mesh?), it isn't shown", a_shape);
					return "missing";
				}
				if (a_file && !PutOn(geometry, a_file)) {
					++a_problems;
					REX::WARN("bike look: can't read {}, {} isn't shown", a_file, a_shape);
					a_file = nullptr;
				}
				geometry->SetAppCulled(!a_file);
				return a_file ? std::format("shown, {}", Wears(geometry)) : "hidden";
			}

			void Dress(RE::NiAVObject* a_root, const Look& a_look, const Files& a_files, const Files& a_before)
			{
				const double start = Platform::NowSeconds();
				int          done = 0, problems = 0;
				int          thirdHad = 0, thirdNotLighting = 0;  // build 88
				std::string  wears, waits;
				double       last = start;
				const auto   slow = [&](const char* a_name) {  // for the log: which shape took long, its pictures weren't in memory (once 2.3 s, TEST.md build 220 Test 1)
					const double now = Platform::NowSeconds();
					if (now - last >= 0.005) {
						waits += std::format(" {} {:.0f}", a_name, (now - last) * 1000.0);
					}
					last = now;
				};
				for (const auto& [name, part] : kShapes) {
					const auto file = a_files[part];
					if (file == a_before[part]) {
						continue;
					}
					const auto shape = a_root->GetObjectByName(RE::BSFixedString(name));
					const auto geometry = shape ? shape->IsGeometry() : nullptr;
					if (!geometry) {
						++problems;
						REX::WARN("bike look: no shape {} in the mesh (old mesh?)", name);
					} else if (int third = 0; PutOn(geometry, file, &third)) {
						slow(name);
						++done;
						thirdHad += third == 1;
						thirdNotLighting += third < 0;
						wears += std::format(" {}={}", name, Wears(geometry));
					} else {
						++problems;
						REX::WARN("bike look: can't read {}", file);
					}
				}
				if (a_files[kLettering] != a_before[kLettering]) {
					wears += std::format(" lettering: {}", ShowOrHide(a_root, kLetteringShape, a_files[kLettering], problems));
					slow(kLetteringShape);
				}
				for (const auto& [name, place] : kBagShapes) {  // build 185
					if (a_files[place] != a_before[place]) {
						wears += std::format(" {}: {}", name, ShowOrHide(a_root, name, a_files[place], problems));
						slow(name);
					}
				}
				if (a_files[kFenders] != a_before[kFenders]) {  // build 224: the game's own switch for showing a shape, once per change
					const auto on = Fenders::shown.load();
					for (const auto& [name, which, with] : kFenderShapes) {
						const auto shape = a_root->GetObjectByName(RE::BSFixedString(name));
						if (shape) {
							shape->SetAppCulled(Fenders::On(on, which) != with);
						} else {
							++problems;
							REX::WARN("bike look: no shape {} in the mesh (old mesh?)", name);
						}
					}
					wears += std::format(" fenders: {}", a_files[kFenders]);
				}
				std::string wrecked;
				for (std::size_t i = 0; i < kParts; ++i) {
					if (a_files[i] == kWreckFile) {
						wrecked += std::format(" {}", BikeWear::kNames[i]);
					}
				}
				REX::INFO("bike look: {}, {}, wrecked:{}: {} shapes changed{}, {} problems, {:.1f} ms;{}", Name(a_look), Holotape::Weathered() ? "weathered" : "clean", wrecked.empty() ? " nothing" : wrecked, done,
					a_before[kLettering] == kNotKnown ? " (all of them: this model's first look)" : "", problems, (Platform::NowSeconds() - start) * 1000.0, wears);
				if (!waits.empty()) {
					REX::INFO("bike look: ms for each shape that took 5 or more:{}", waits);
				}
				if (done > 0) {
					REX::INFO("bike look: the sun's third shadow band had commands on {} of the {} changed shapes, thrown away{}", thirdHad, done,
						thirdNotLighting ? std::format("; {} not lighting shapes, left alone", thirdNotLighting) : std::string{});
				}
			}
		}

		// Build 90: a look to put on, handed from UpdateLook (the player's update, on the job lists' serving thread while the main thread
		// finishes the frame) to the game's main thread right after the drawing (PutOnPendingLook, from AfterFrameWaitHook).
		struct PendingLook
		{
			RE::NiAVObject* root{ nullptr };  // the bike's 3D it is for (checked against the bike's 3D before it is put on)
			BikeLook::Look  look{};
			BikeLook::Files files{};
			double          askedAt{ 0.0 };
		};
		std::mutex        g_pendingLookLock;
		PendingLook       g_pendingLook;
		std::atomic<bool> g_lookWaiting{ false };
		bool              g_lookAfterDrawing{ false };  // the hook is in (InstallLookAfterDrawing)
		std::thread::id   g_gameMainThread;             // the thread that loaded the plugin: the game's main one, which draws (S().mainThread is the player update's)

		void DropPendingLook()
		{
			std::scoped_lock lock(g_pendingLookLock);
			g_pendingLook = {};
			g_lookWaiting = false;
		}

		// gives the bike's 3D the wanted look if it doesn't wear it yet: after a change, when a part has broken or been repaired
		// (build 70), or when the game has made new 3D.
		// Called from Frame, in the player's update (after the world is drawn, while the main thread finishes the frame: CRASHES.md,
		// "Where the player's update sits in the frame"). Since build 90 it only
		// decides: the look is put on by the main thread after the drawing (PutOnPendingLook), or here if that hook isn't in.
		void UpdateLook()
		{
			auto& s = S();
			auto& p = s.parts;
			const bool mayBreak = BikeWear::MayBreak() || s.engineWater.ready;  // build 142: water breaks an engine that was whole, too
			BikeMesh::KeepWreckReady(mayBreak);
			Pieces::KeepReady(mayBreak);
			if (!p.root) {
				return;
			}
			const auto look = BikeLook::shown.load();
			const auto files = BikeMesh::FilesOf(look);
			if (!g_lookAfterDrawing) {  // as up to build 89
				if (files != p.worn) {
					BikeMesh::Dress(p.root, look, files, p.worn);
					p.worn = files;
				}
				return;
			}
			std::scoped_lock lock(g_pendingLookLock);
			auto&            w = g_pendingLook;
			if (files == p.worn) {
				w = {};  // back to what it wears before it was put on (or nothing waiting)
				g_lookWaiting = false;
				return;
			}
			if (g_lookWaiting && w.root == p.root && w.files == files) {
				return;  // waiting already
			}
			if (!g_lookWaiting || w.root != p.root) {
				w.askedAt = Platform::NowSeconds();
			}
			w.root = p.root;
			w.look = look;
			w.files = files;
			g_lookWaiting = true;
		}

		// the game's main thread, right after the frame's drawing and its wait for the job threads (build 90)
		void PutOnPendingLook()
		{
			if (!g_lookWaiting.load()) {
				return;
			}
			PendingLook w;
			{
				std::scoped_lock lock(g_pendingLookLock);
				w = std::exchange(g_pendingLook, {});
				g_lookWaiting = false;
			}
			auto&        p = S().parts;
			const double waited = (Platform::NowSeconds() - w.askedAt) * 1000.0;
			const auto   bike = CrateRef();
			if (!w.root || !bike || bike->Get3D() != w.root || p.root != w.root) {
				REX::INFO("bike look: not put on, the bike's 3D changed or went before the moment after the drawing ({:.1f} ms); a new 3D is given its look anew", waited);
				return;
			}
			BikeMesh::Dress(w.root, w.look, w.files, p.worn);
			p.worn = w.files;
			REX::INFO("bike look: put on {} right after the frame's drawing, {:.1f} ms after it was asked for",
				std::this_thread::get_id() == g_gameMainThread ? "by the game's main thread" : "by ANOTHER thread than the game's main one", waited);
			Handlebar1st::FollowFork();  // build 91: the handlebar copy's look with the fork's, at the same moment
		}

		// ------------------------------------------------------------------ riding camera
		// The game keeps its own third-person rotation (mouse/stick orbit, pitch); only the position is replaced:
		// on the line through a look-at point above the bike (rider's chest), at an ini distance scaled by the
		// game's zoom, pulled in where a ray from the look-at point hits something.

		bool ComputeRideCamera(RE::ThirdPersonState* a_state)
		{
			auto&       s = S();
			auto&       c = s.cam;
			const auto& cfg = Cfg();
			if (!cfg.camEnabled || !s.riding || !a_state) {
				c.active = false;
				return false;
			}
			const auto ref = CrateRef();
			const auto bike3D = ref ? ref->Get3D() : nullptr;
			const auto player = Player();
			if (!bike3D || !player) {
				return false;
			}
			const double now = Platform::NowSeconds();
			const float dt = c.lastCompute > 0.0 ? static_cast<float>(std::clamp(now - c.lastCompute, 0.0, 0.1)) : 0.0f;
			c.lastCompute = now;

			RE::NiQuaternion q;
			a_state->GetRotation(q);
			const Mat3 M = Quat{ q.w, q.x, q.y, q.z }.ToMat3();

			if (!c.active) {
				// first frame of this ride
				c.active = true;
				c.zoom0 = a_state->currentZoomOffset;
				c.collDist = -1.0f;
				c.havePos = false;
				if (cfg.camDefaultPitchDeg != 0.0f) {
					c.pitchSet = cfg.camPitchSign * cfg.camDefaultPitchDeg * 0.0174533f;
					player->data.angle.x = c.pitchSet;
				}
				const Vec3 f = M.Col(1);
				REX::INFO("camera: getting on, she faces {:.0f} deg, the camera looks toward {:.0f} deg", player->data.angle.z * 57.29578f,
					std::atan2(f.x, f.y) * 57.29578f);
			}
			// the camera's own Y axis is forward: the game's third-person update (ID 2248456) builds the rotation that way, whatever
			// she faces. Up to build 25 this was guessed at each mount and could come out wrong when she faced a diagonal.
			const Vec3 fwd = M.Col(1).Normalized();
			c.lastFwdZ = fwd.z;
			c.compass = std::fabs(fwd.z) < 0.98f && std::fabs(RideCamera::Wrap(std::atan2(fwd.x, fwd.y) - a_state->freeRotation.x)) < 0.05f;  // build 247
			c.notCompass += !c.compass;

			// look-at point: above the bike's ground point, vertical motion smoothed
			const Vec3 target = ToMetres(bike3D->world.translate) + Vec3{ 0, 0, cfg.camPivotHeightM };
			if (!c.havePos || cfg.camVerticalLagRate <= 0.0f) {
				c.pivot = target;
			} else {
				const float k = 1.0f - std::exp(-cfg.camVerticalLagRate * dt);
				c.pivot = { target.x, target.y, c.pivot.z + (target.z - c.pivot.z) * k };
			}

			// distance, scaled by the game's zoom relative to when we got on
			c.lastZoom = a_state->currentZoomOffset;
			float dist = cfg.camDistanceM * (1.0f + cfg.camZoomInfluence * (a_state->currentZoomOffset - c.zoom0));
			dist = std::clamp(dist, cfg.camMinDistanceM, cfg.camMaxDistanceM);

			// collision: pull in at once, ease back out
			float allowed = dist;
			c.hit = false;
			const float start = std::clamp(cfg.camCollisionStartM, 0.0f, dist);
			if (cfg.camCollision && dist > start + 0.05f) {
				// starts behind the look-at point, clear of the rider and the bike (the look-at point is in the rider's chest)
				const auto r = CastRayLayer(c.pivot - fwd * start, c.pivot - fwd * (dist + cfg.camCollisionPadM), s.rayLayer,
					cfg.camLayerMask ? cfg.camLayerMask : ~0ull);
				if (r.hit.hit) {
					c.hit = true;
					c.hitWhat = r.what;
					c.hitLayer = r.layerHit;
					c.hitDist = start + r.hit.distance;
					allowed = std::clamp(start + r.hit.distance - cfg.camCollisionPadM, start, dist);
				}
			}
			if (c.collDist < 0.0f || allowed < c.collDist) {
				c.collDist = allowed;
			} else {
				c.collDist += (allowed - c.collDist) * (1.0f - std::exp(-cfg.camCollisionRecoverRate * dt));
			}
			c.lastDist = c.collDist;
			c.pos = c.pivot - fwd * c.collDist;
			c.havePos = true;

			return true;
		}

		// What hides her while she rides seen from outside, only watched since build 99. Up to build 98 the fade was undone here after
		// every update (curPlayerVisible and her root's fadeAmount set to 1): the game faded her when its own camera spot, not the one
		// drawn, came inside her. Since build 99 the game's question whether its camera is inside her is answered "no" while she
		// rides (FadeInsideAskHook), as for anyone sitting in furniture; here the frames it still fades her are counted: curPlayerVisible
		// below fMinTimeInvisible (the game's own minimum time unseen, which goes on after a "no") and her root's fade below full.
		// Build 98: her third-person body culled and zoomingInto1st are only watched. Both are the game's own one-frame steps at a
		// view change: entering third person, the switch to her third-person body is queued by the update and run by the main
		// thread before the next frame is drawn; the zoom flag is left on this state when the view key's zoom switches to first
		// person inside the update, and the next Begin clears it (PROGRESS.md, Engine research, the camera bullet's "The three
		// rare hides").
		// Build 95: show3rdPersonModel (ThirdPersonState+0x12A) is no longer set here. It is the game's one-time request, set by
		// the state's Begin, to switch her to her third-person body; the next Update queues that switch (QueueShow1stPerson with
		// false) and clears it. Set again after every update since phase 4 build 6, it made the game queue the switch every frame
		// (PROGRESS.md, Engine research, the camera bullet "For the audit of the riding workarounds", More).
		void WatchRiderHidden(RE::ThirdPersonState* a_state)
		{
			auto& s = S();
			if (!s.riding || !Cfg().camEnabled || !Cfg().camOverridePosition) {
				s.cam.culledLast = false;
				return;
			}
			auto&      c = s.cam;
			const auto pc = RE::PlayerCamera::GetSingleton();
			const auto player = Player();
			// Build 97: only watched. The game turns free rotation off only while her weapon is out, or while she moves with
			// screen-space movement off (ThirdPersonState slot 0x13, 102DDA0), and neither can come from her controls while she
			// rides. Up to build 96 it was turned back on here (PROGRESS.md, Engine research, the camera bullet's "Free camera
			// rotation").
			if (!a_state->freeRotationEnabled) {
				++c.noFreeRotation;
				c.noFreeRotationWeapon = player ? static_cast<int>(player->weaponState) : -1;
			}
			if (a_state->zoomingInto1st) {
				++c.into1st;
				if (pc && pc->currentState.get() != a_state) {
					++c.into1stLeft;  // the game has already gone to first person
				}
			}
			static REL::Relocation<const float*> minTimeInvisible{ REL::ID(2664588) };  // fMinTimeInvisible:Camera (0.05)
			if (pc && pc->curPlayerVisible < *minTimeInvisible) {
				++c.hiddenFade;
			}
			const auto root = player ? player->Get3D(false) : nullptr;
			const bool culled = root && root->GetAppCulled();
			if (culled) {
				++c.hiddenCulled;
				if (c.culledLast) {
					++c.culledAgain;  // the game's switch to her third-person body hasn't run since the last update
				}
			}
			c.culledLast = culled;
			if (root && root->fadeAmount < 1.0f) {
				++c.fadedRoot;
			}
		}

		// The game places the camera node inside its state update (GetTranslation is never called), so the camera root is
		// moved itself. Its parent is the scene root (identity); otherwise shift by the world difference.
		// Build 240: its place itself is written, no longer the way there from where the node was drawn. The two are the same only while the
		// node is drawn where its own place says. Another mod may have moved the drawn one alone (Full Body First Person does, by the
		// 12 forward and 6 up of its view), and then the view ended up as far off to the other side: the core went in beside its hole.
		void MoveCameraRoot(RE::NiNode* a_root, const RE::NiPoint3& a_to)
		{
			Vec3 to = FromNi(a_to);
			if (a_root->parent) {  // it has one, standing at the world's own zero
				const auto on = ToXf(a_root->parent->world);
				to = on.R.Transposed() * (to - on.t) * (1.0f / on.s);
			}
			a_root->local.translate = { to.x, to.y, to.z };
			RE::NiUpdateData ud{};
			a_root->Update(ud);
		}

		// Build 50: while she works on the bike the camera stands in one place, worked out from the bike when she's put there: 35 degrees to
		// the left of the way she faces, looking 28 degrees down, with the whole bike to the right of the list. The game writes one
		// place and one direction into this node at the end of its own update; this is written over them. What the player's own view
		// is made of (angles, zoom) isn't touched, so it's still there afterwards.
		// (Build 49 turned the player's view instead. With her weapon away that view's direction is a compass direction, not one
		// relative to her (102ECB0 asks C9D310, bUseScreenSpaceMovement), so it came out wrong, and its tilt was the player's.)
		void ApplyKneelView()
		{
			const auto& k = S().kneel;
			const auto  pc = RE::PlayerCamera::GetSingleton();
			const auto  root = pc ? pc->cameraRoot.get() : nullptr;
			if (!k.fixedView || !root || !pc->QCameraEquals(RE::CameraState::k3rdPerson)) {
				return;
			}
			root->local.rotate = k.look;
			MoveCameraRoot(root, k.eye);
		}

		using CamStateUpdateFn = void (*)(RE::ThirdPersonState*, void*);
		CamStateUpdateFn g_originalCamStateUpdate{ nullptr };
		void             CamStateUpdateHook(RE::ThirdPersonState* a_this, void* a_next)
		{
			auto&      c = S().cam;
			const auto pc = RE::PlayerCamera::GetSingleton();
			RE::NiNode* root = pc ? pc->cameraRoot.get() : nullptr;
			// where the camera was drawn last frame vs what we asked for (proof the override sticks)
			if (root && c.active && c.havePos && c.rootWrites > 0) {
				c.rendered = (ToMetres(root->world.translate) - c.pos).Length();
				c.maxRendered = std::max(c.maxRendered, c.rendered);
			}
			g_originalCamStateUpdate(a_this, a_next);
			ApplyKneelView();
			++c.updates;
			WatchRiderHidden(a_this);
			if (!S().riding) {
				return;
			}
			c.stateRan = true;
			if (!Cfg().camEnabled || !Cfg().camOverridePosition || !c.active || !c.havePos) {
				return;
			}
			// Build 23: the bike moves after this, so its place isn't known yet. Until PlaceRideCamera sets the camera for this
			// frame, keep it where it was drawn last: the rest of the game's player update reads it (where sounds are heard
			// from, the camera's collision body).
			const auto g = ToGame(c.pos);
			c.stateT = ToMetres(a_this->translation);
			c.gameDiff = (c.stateT - c.pos).Length();
			a_this->translation = g;
			if (root) {
				c.rootBefore = ToMetres(root->world.translate);
				c.rootHasParent = root->parent != nullptr;
				MoveCameraRoot(root, g);
			}
		}

		// Build 23: places the riding camera once the bike has moved, so both are drawn at the same moment. The game updates its
		// camera inside the player's update (FUN_140D58F50 -> FUN_140D5A670 -> FUN_141025E20), which runs before our frame step
		// moves the bike. Up to build 22 the camera was computed in there, from where the bike was the frame before, so the gap
		// between them changed with every frame's length (6 to 13 ms): the bike seemed to vibrate.
		void PlaceRideCamera()
		{
			auto& c = S().cam;
			// only when the game has just updated the third-person camera while riding: not in VATS or menus, and not on the frame
			// she gets on, when the camera doesn't face along the bike yet
			const bool ran = c.stateRan;
			c.stateRan = false;
			if (!ran || !Cfg().camOverridePosition) {
				return;
			}
			const auto pc = RE::PlayerCamera::GetSingleton();
			const auto state = pc ? pc->GetState(RE::CameraState::k3rdPerson) : RE::BSTSmartPointer<RE::TESCameraState>{};
			const auto tps = static_cast<RE::ThirdPersonState*>(state.get());
			const bool had = c.havePos;
			const Vec3 before = c.pos;
			if (!tps || pc->currentState.get() != tps || !ComputeRideCamera(tps)) {
				return;
			}
			const auto g = ToGame(c.pos);
			tps->translation = g;
			if (RE::NiNode* root = pc->cameraRoot.get()) {
				MoveCameraRoot(root, g);
				++c.rootWrites;
			}
			c.step = had ? (c.pos - before).Length() : 0.0f;
			c.maxStep = std::max(c.maxStep, c.step);
		}

		// "Riding Camera: Follow" (build 247): before the game's update works the view out, its direction is turned along with the bike, as a stick
		// would turn it. Only with that setting: as the mod comes, the view stays where the player left it (Arli).
		void TurnViewWithBike(float a_delta)
		{
			auto&      c = S().cam;
			const auto tps = Holotape::RidingCamera() == RideCamera::Mode::kFollow ? ViewFromOutside() : nullptr;
			if (!tps || !c.compass || !c.havePos) {
				c.follow.Reset();
				c.hasLeft = false;
				return;
			}
			const float pitch = Player()->data.angle.x + tps->freeRotation.y;
			const float moved = std::hypot(RideCamera::Wrap(tps->freeRotation.x - c.leftX), pitch - c.leftPitch);
			const bool  looked = c.hasLeft && moved > 4.0f * RideCamera::kRad * a_delta;  // more than 4 degrees a second
			c.lookedFrames += looked;
			const float turn = c.follow.Step(BikeForCamera(), tps->freeRotation.x, looked, a_delta);
			if (turn != 0.0f) {
				tps->freeRotation.x = std::remainder(tps->freeRotation.x + turn - 3.1415927f, 6.2831853f) + 3.1415927f;  // 0 to 360 degrees
			}
			c.turned += turn;
			c.leftX = tps->freeRotation.x;
			c.leftPitch = pitch;
			c.hasLeft = true;
		}

		using CamGetTranslationFn = void (*)(const RE::ThirdPersonState*, RE::NiPoint3&);
		CamGetTranslationFn g_originalCamGetTranslation{ nullptr };
		void                CamGetTranslationHook(const RE::ThirdPersonState* a_this, RE::NiPoint3& a_out)
		{
			g_originalCamGetTranslation(a_this, a_out);
			auto& c = S().cam;
			++c.gets;
			if (S().riding && Cfg().camEnabled && Cfg().camOverridePosition && c.active && c.havePos) {
				a_out = ToGame(c.pos);
			}
		}

		// ------------------------------------------------------------------ riding seen through her own eyes (build 79)

		// The game's first-person view stands at her position plus the place of one node of her first-person body, and is
		// turned as that node is turned, plus how far she looks aside and down (FirstPersonState::Update 10204F0, with
		// GetTranslation 1021050 and GetRotation 1020FA0). That node is the NiCamera under the body's "Camera" bone, picked
		// by the game when that body loads (1021290, kept at FirstPersonState+0x50). The first-person body is placed from
		// her position: its root stays near 0 (D7C430).
		// While she rides seen through her eyes, the game is given her eyes there. The whole first-person body is moved (its
		// "Root" bone) so that node is at her eyes, carried along with her posed head, and the "Camera" bone is turned as her
		// head is tilted up or down and to the side, but not round: the view looks along the bike. Looking around is the
		// game's own look for sitting (1021BE0) with the limits agreed with Arli, and the look controls don't turn her body.
		// The game places the view in its update, before the bike's frame step moves her: so, as PlaceRideCamera does for
		// the view from outside (build 23), the view is placed once more after the step, from the game's own two getters.

		const Vec3 kEyeRest{ 0.0f, 3.98f, 120.69f };      // the first-person camera bone standing, in her animation (model space)
		const Vec3 kHeadRest{ 0.0f, -0.882f, 120.844f };  // the HEAD bone standing (skeleton.nif)
		int        g_fpHooks = 0;                         // of the 3 calls taken over (InstallFirstPersonHooks)

		bool FirstPersonHooksIn() { return g_fpHooks == 3; }

		RE::TESCameraState* FirstPersonState()
		{
			const auto cam = Camera();
			return cam ? cam->GetState(RE::CameraState::kFirstPerson).get() : nullptr;  // the camera keeps its own reference
		}

		// Build 105: the game has the first-person view for the Pip-Boy. PlayerCamera::StartPipboyMode (1027160) sets this byte as the
		// Pip-Boy starts to come up (also for a terminal or a holotape shown in it; from outside it switches the camera to first
		// person too), StopPipboyMode (1027250) clears it when it's away again (OnPipboyClosed) or didn't come up (OnPipboyOpenAnimFailed).
		REL::Relocation<const std::uint8_t*> g_pipboyView{ REL::ID(2701328) };
		bool                                 PipboyView() { return *g_pipboyView != 0; }

		// riding, seen through her own eyes, and no core going in (that view is its own, build 53)
		bool FirstPersonRiding()
		{
			const auto& s = S();
			const auto  cam = s.riding && FirstPersonHooksIn() && !Inserting() ? Camera() : nullptr;
			return cam && cam->QCameraEquals(RE::CameraState::kFirstPerson);
		}

		// fFirstPersonDisablePOVLerpDPS ([Camera]) and the frame time the game's look for sitting (1021BE0) eases back with; build 79b:
		// the frame's real time, which the look controls are a rate over (DDB1A0 divides the mouse's movement by it), and
		// fPitchSpeedRatio ([Controls], 0.5625), the share of that rate the player's own movement takes for up and down (D7F8A0)
		REL::Relocation<const float*> g_sitBackRate{ REL::ID(2664493) };
		REL::Relocation<const float*> g_frameTime{ REL::ID(2703181) };
		REL::Relocation<const float*> g_frameTimeReal{ REL::ID(2703182) };
		REL::Relocation<const float*> g_pitchSpeedRatio{ REL::ID(326889) };
		REL::Relocation<const float*> g_rotSpeedCondScaleMin{ REL::ID(534805) };  // fRotSpeedCondScaleMin ([Pathfinding], 0.5)

		// build 79c: how fast she turns on foot for each unit of the look controls (rad/s). The player's movement for her controls
		// (3E6C90) multiplies their rate by her movement type's turn speed, for turning (yaw) and up and down (pitch) each, the
		// first column (standing still) when she stands; the game's MaxSpeeds have them after RotationSpeedCondition (CB25F0: x the
		// actor value / 100, at least fRotSpeedCondScaleMin). Read from Player_Default_MT (Fallout4.esm 0A02B9): pi for both, as in
		// every movement type she has on foot (unarmed, armed, sneaking, in power armor); pi if it can't be read.
		struct TurnSpeed
		{
			float yaw{ 3.14159265f }, pitch{ 3.14159265f }, cond{ 1.0f };
			bool  fromRecord{ false };
		};
		TurnSpeed OnFootTurnSpeed()
		{
			TurnSpeed t;
			if (const auto mt = RE::TESForm::GetFormByID<RE::BGSMovementType>(0x000A02B9)) {
				const auto& sp = mt->movementTypeData.defaultData.speeds;
				constexpr auto kPitch = std::to_underlying(RE::Movement::SPEED_DIRECTION::kPitch);
				constexpr auto kYaw = std::to_underlying(RE::Movement::SPEED_DIRECTION::kYaw);
				if (sp[kYaw][0] > 0.0f && sp[kPitch][0] > 0.0f) {
					t.yaw = sp[kYaw][0];
					t.pitch = sp[kPitch][0];
					t.fromRecord = true;
				}
			}
			const auto av = RE::ActorValue::GetSingleton();
			const auto player = Player();
			if (av && av->rotationSpeedCondition && player) {
				t.cond = std::max(*g_rotSpeedCondScaleMin, player->GetActorValue(*av->rotationSpeedCondition) * 0.01f);
			}
			t.yaw *= t.cond;
			t.pitch *= t.cond;
			return t;
		}

		// FirstPersonState::Update's call to the game's look for sitting (1021BE0). While she rides seen through her eyes this
		// is that look with the speed of looking round on foot (build 79b, Arli: "the cam movement should be the same as that";
		// 79c: with her turn speed on foot, which 79b left out, so it turned a third as fast),
		// back to the middle at fFirstPersonDisablePOVLerpDPS while looking is switched off, with the limits agreed with Arli
		// (the game's own are 90 aside, 40 down and 80 up). Otherwise, and when the game holds the view still (+0x80), the game's own.
		// The speed: the look controls are a rate, per second of real time (LookHandler, DDB1A0; the stick's speed-up when held
		// all the way is in it). On foot the player's movement multiplies it by her turn speed (OnFootTurnSpeed, pi), and up and
		// down by fPitchSpeedRatio too (DDC9A0 writes the rate in, 3E6C90 multiplies, D7F8A0 scales the pitch), over the frame's
		// time. The look for sitting added fFirstPersonSittingRotationSpeedX/Y (0.1, 0.05) of it each frame with no frame time:
		// at Arli's 108 frames a second about 3.4 times the turn on foot, and faster still the higher the frame rate.
		using SitLookFn = void (*)(RE::TESCameraState*);
		SitLookFn g_originalSitLook{ nullptr };
		void      SitLookHook(RE::TESCameraState* a_state)
		{
			auto& s = S();
			auto& fp = s.fp;
			fp.stateRan = true;
			auto* const b = reinterpret_cast<std::byte*>(a_state);
			if (!FirstPersonRiding() || *reinterpret_cast<const std::uint8_t*>(b + 0x80) != 0) {
				g_originalSitLook(a_state);
				return;
			}
			if (std::this_thread::get_id() != s.mainThread) {
				++fp.offThread;
			}
			static REL::Relocation<bool (*)(RE::BSInputEnableManager*, std::uint32_t)> userEventEnabled{ REL::ID(2268248) };
			float&     aside = *reinterpret_cast<float*>(b + 0x60);
			float&     down = *reinterpret_cast<float*>(b + 0x64);
			// build 105: while the Pip-Boy is up the game's own look runs (she isn't seated in its eyes, so it looks straight ahead,
			// where the Pip-Boy's raise brings it); her look is kept as it came up and put back once it's away
			if (PipboyView()) {
				if (!fp.pipLookKept) {
					fp.pipAside = aside;
					fp.pipDown = down;
					fp.pipLookKept = true;
				}
				g_originalSitLook(a_state);
				return;
			}
			if (fp.pipLookKept) {
				aside = fp.pipAside;
				down = fp.pipDown;
				fp.pipLookKept = false;
			}
			const auto  mgr = RE::BSInputEnableManager::GetSingleton();
			const auto  pc = RE::PlayerControls::GetSingleton();
			const float aside0 = aside, down0 = down;  // for the log (79c)
			if (mgr && pc && userEventEnabled(mgr, std::to_underlying(RE::UserEvents::USER_EVENT_FLAG::kLooking))) {
				const float dt = *g_frameTimeReal;
				aside += pc->data.lookInputVec.x * fp.turnYaw * dt;
				down -= pc->data.lookInputVec.y * fp.turnPitch * *g_pitchSpeedRatio * dt;
				if (pc->lookHandler) {
					fp.lookHeld = std::max(fp.lookHeld, pc->lookHandler->thumbstickMaxedSec);
				}
			} else if (aside != 0.0f) {
				const float d = *g_sitBackRate * *g_frameTime;  // as the game: back to the middle while looking is switched off
				aside = std::abs(aside) <= d ? 0.0f : aside - std::copysign(d, aside);
			}
			const auto&     cfg = Cfg();
			constexpr float kRad = 0.0174532925f;
			// build 81b: less far aside the further down she looks, so her sleeves' open ends stay out of view (LookLimit.h; build 104:
			// looking down at the edge brings the view in along it)
			const LookLimit::Limits lim{ cfg.fpLookSideDeg * kRad, std::min(cfg.fpLookSideDownDeg, cfg.fpLookSideDeg) * kRad, cfg.fpLookUpDeg * kRad, cfg.fpLookDownDeg * kRad };
			LookLimit::Clamp(lim, aside, down);
			fp.lookTurned += std::abs(aside - aside0);
			fp.lookTilted += std::abs(down - down0);
			++fp.looks;
		}

		// The player's movement (D7F8A0) asks the camera whether the look controls may turn her (102B1E0; the game says no in
		// its free camera) and whether her pitch is held (1027080; the game says yes while it holds the view still). While she
		// rides seen through her eyes: no and yes. The bike turns her, and her looking is the view's own (SitLookHook).
		using CameraAskFn = bool (*)(RE::PlayerCamera*);
		CameraAskFn g_originalYawGate{ nullptr };
		CameraAskFn g_originalPitchLock{ nullptr };
		bool        YawGateHook(RE::PlayerCamera* a_camera)
		{
			if (FirstPersonRiding()) {
				++S().fp.yawGates;
				return false;
			}
			return g_originalYawGate(a_camera);
		}
		bool PitchLockHook(RE::PlayerCamera* a_camera)
		{
			if (FirstPersonRiding()) {
				++S().fp.pitchLocks;
				return true;
			}
			return g_originalPitchLock(a_camera);
		}

		using Hooks::CallsTo;

		// the three calls riding in first person needs, all or none. Without them she is kept in third person while riding,
		// as up to build 78 (KeepRideView).
		void InstallFirstPersonHooks()
		{
			const std::uintptr_t look = Hooks::Place(2248260, 0x77, 0x60);   // FirstPersonState::Update: call 1021BE0, the look for sitting
			const std::uintptr_t yaw = Hooks::Place(2233281, 0x42, 0x38);    // the player's movement: call 102B1E0
			const std::uintptr_t pitch = Hooks::Place(2233281, 0x57, 0x4D);  // the player's movement: call 1027080
			const bool lookOk = CallsTo(look, REL::ID(2248271).address());
			const bool yawOk = CallsTo(yaw, REL::ID(2248414).address());
			const bool pitchOk = CallsTo(pitch, REL::ID(2248355).address());
			auto&      tramp = REL::GetTrampoline();
			if (!lookOk || !yawOk || !pitchOk || tramp.free_size() < 3 * 16) {  // each call takes 14 bytes there
				REX::ERROR("first person hooks: not installed (the look for sitting {}, the turn gate {}, the pitch lock {}, room for them {} bytes): she is kept in third person while riding",
					lookOk ? "as expected" : "changed by something else", yawOk ? "as expected" : "changed by something else", pitchOk ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalSitLook = reinterpret_cast<SitLookFn>(tramp.write_call<5>(look, reinterpret_cast<std::uintptr_t>(&SitLookHook)));
			g_originalYawGate = reinterpret_cast<CameraAskFn>(tramp.write_call<5>(yaw, reinterpret_cast<std::uintptr_t>(&YawGateHook)));
			g_originalPitchLock = reinterpret_cast<CameraAskFn>(tramp.write_call<5>(pitch, reinterpret_cast<std::uintptr_t>(&PitchLockHook)));
			g_fpHooks = 3;
			const auto base = REX::FModule::GetExecutingModule().GetBaseAddress();
			REX::INFO("first person hooks: the look for sitting (Fallout4.exe+{:X}), the turn gate (+{:X}) and the pitch lock (+{:X}) taken over for riding seen through her eyes; looking round as on foot (her turn speed on foot over the frame's real time, now {:.4f} s; up and down x{} as fPitchSpeedRatio), back to the middle at {}/s",
				look - base, yaw - base, pitch - base, *g_frameTimeReal, *g_pitchSpeedRatio, *g_sitBackRate);
		}

		// ------------------------------------------------------------------ build 239: her hands on the bike as wide as the world
		// In first person the camera has two widths of view: the world's (PlayerCamera::worldFOV) and that of what she holds, her own arms
		// (firstPersonFOV), drawn by a second camera (ID 2318293). As the game starts both are fDefault1stPersonFOV, so they are the same
		// unless something sets one alone: the console's "fov 70 90" (the first number is the arms', the second the world's in first person)
		// and the mods for the arms' width do. Then what we put on the bike, her arms and the handlebar's copy (build 80e), was drawn at
		// another size than the bike: a second handlebar beside the bike's own, and a core that goes in beside the hole. (Build 80 took the
		// two for always the same.) So the game's one question for the arms' width, asked as each frame's drawing is set up, is answered
		// with the world's while they are on the bike. Nothing is set, so on foot, with a weapon and at the Pip-Boy everything stays as
		// the player has it, and nothing of it is in the save.
		using CameraWidthFn = float (*)(RE::PlayerCamera*);
		CameraWidthFn     g_originalArmsWidth{ nullptr };
		std::atomic<bool> g_armsOnBike{ false };  // her first-person arms are put where the bike is (NoteArmsOnBike, each frame's update)

		float WorldWidth(RE::PlayerCamera* a_camera)
		{
			static REL::Relocation<CameraWidthFn> world{ REL::ID(2248398) };  // 1029EB0
			return world(a_camera);
		}

		float ArmsWidthHook(RE::PlayerCamera* a_camera)
		{
			if (a_camera && g_armsOnBike.load(std::memory_order_relaxed) && a_camera->QCameraEquals(RE::CameraState::kFirstPerson)) {
				return WorldWidth(a_camera);
			}
			return g_originalArmsWidth(a_camera);
		}

		void InstallArmsWidthHook()
		{
			const std::uintptr_t site = Hooks::Place(2228974, 0x3D1, 0x3DD);
			const bool           asKnown = CallsTo(site, REL::ID(2248399).address());  // 1029F80
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("first person: her hands on the bike keep a width of view of their own (the game's question at Fallout4.exe+{:X} {}, room {} bytes): with another one than the world's the handlebar is seen twice",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalArmsWidth = reinterpret_cast<CameraWidthFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&ArmsWidthHook)));
			REX::INFO("first person: her hands are drawn as wide as the world while they are on the bike (the game's question at Fallout4.exe+{:X}); trampoline room left {} bytes", site - base, tramp.free_size());
		}

		// once a frame, after her view is placed: are her first-person arms on the bike, riding or putting a core in?
		void NoteArmsOnBike()
		{
			const auto& s = S();
			const bool  on = (s.fp.on && s.fp.armsOk && !s.fp.pipboy) || (Inserting() && s.insert.ownEyes);
			if (g_armsOnBike.exchange(on, std::memory_order_relaxed) == on || !on || !g_originalArmsWidth) {
				return;
			}
			if (const auto cam = Camera()) {
				const float own = g_originalArmsWidth(cam), world = WorldWidth(cam);
				if (std::abs(own - world) > 0.05f) {
					REX::INFO("first person: her hands would be drawn {:.1f} deg wide and the world {:.1f}: the world's for both while they are on the bike", own, world);
				}
			}
		}

		// ------------------------------------------------------------------ build 244: the Pip-Boy on the arm that is seen
		// The mod Full Body First Person shows her outside body in first person, and with no weapon out it switches her first-person
		// Pip-Boy, suit and hands off. On the bike her first-person hands and sleeves are drawn all the same, over the world, but the
		// Pip-Boy, which is no skin, keeps to its switch: the one seen was the outside body's, in the world, with the sleeve over it.
		// So while her first-person arms are on the bike the Pip-Boy on them is switched on, if it is off and the outside one is what
		// is shown in its place. That mod switches it off anew in every frame, before this, so once isn't enough (tried): this is done
		// in every frame too, agreed with Arli as the workaround it is. It is only whether that model is drawn: nothing of it is in the
		// save and nothing is to be put back, as that mod's own state is there again a frame later. Nobody having switched it off, or
		// somebody having hidden the outside one as well, nothing is done. After NoteArmsOnBike, each frame's update.
		void ShowPipboyOnArm()
		{
			const auto player = Player();
			if (!player || !g_armsOnBike.load(std::memory_order_relaxed)) {
				return;
			}
			const auto pipboyOf = [&](bool a_firstPerson) -> RE::NiAVObject* {
				const auto& worn = player->GetBiped(a_firstPerson);
				return worn ? worn->GetBipObject(RE::BIPED_OBJECT::kPipboy)->partClone.get() : nullptr;
			};
			const auto mine = pipboyOf(true);
			if (!mine || !mine->GetAppCulled()) {
				return;
			}
			const auto body = player->Get3D(false);
			const auto other = pipboyOf(false);
			if (!body || body->GetAppCulled() || !other || other->GetAppCulled()) {
				return;
			}
			mine->SetAppCulled(false);
			auto& fp = S().fp;
			++fp.pipShown;
			if (!fp.pipNoted) {
				fp.pipNoted = true;
				REX::INFO("first person: the Pip-Boy on her first-person arm is switched off and her outside body's shown instead (another mod's doing): switched on each frame while her arms are on the bike, or her sleeve would cover it");
			}
		}

		// ------------------------------------------------------------------ build 83: held as seated while riding
		// Actor::Move (ID 2229934) asks once whether the actor it moves is seated (ActorState vfunc 0x24, DoGetSitSleepState, at Move+0x143).
		// Seated, it doesn't run the character controller's physics step (gravity, the support check, the switch between on the ground and in
		// the air): it holds the controller at the actor's position, as for anyone in a chair or a vertibird. Not seated, the step ran on her
		// on the seat with nothing under her, and after some seconds of riding it counted her in the air: the game's ActionFall, hidden by the
		// pose, and ActionLand when she got off (build 82 Run 1). Only this question in Move is answered "seated", only for her and only while
		// she rides; everything else still asks the game. Nothing is saved.
		constexpr std::uintptr_t   kSeatedAskOffset = 0x143;
		bool                       g_seatedHook{ false };
		std::atomic<std::uint32_t> g_seatedAnswers{ 0 };  // answered "seated" since the last ride line

		std::int32_t SeatedAskHook(RE::ActorState* a_state)
		{
			if (const auto player = Player(); player && a_state == static_cast<RE::ActorState*>(player) && S().riding) {
				g_seatedAnswers.fetch_add(1, std::memory_order_relaxed);
				return std::to_underlying(RE::SIT_SLEEP_STATE::kIsSitting);
			}
			return std::to_underlying(a_state->DoGetSitSleepState());
		}

		void InstallSeatedHook()
		{
			if (!Cfg().holdSeated) {
				REX::INFO("held as seated while riding: off ([Ride] HoldAsSeated=0), her character controller is moved as before");
				return;
			}
			// lea rbx,[r14+128h]; mov rax,[rbx]; mov rcx,rbx; sete [rbp+160h]; call [rax+120h]  (rcx = the moved actor's ActorState)
			static constexpr std::uint8_t kExpected[] = { 0x49, 0x8D, 0x9E, 0x28, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB,
				0x0F, 0x94, 0x85, 0x60, 0x01, 0x00, 0x00, 0xFF, 0x90, 0x20, 0x01, 0x00, 0x00 };
			const std::uintptr_t site = Hooks::Place(2229934, kSeatedAskOffset, 0x153);
			// 1.10.163: lea rcx,[rdi+128h]; movaps [rsp+1F0h],xmm6; movaps [rsp+1E0h],xmm7; sete [rbp+140h]; call [rax+120h]
			static constexpr std::uint8_t kExpectedThen[] = { 0x48, 0x8D, 0x8F, 0x28, 0x01, 0x00, 0x00, 0x0F, 0x29, 0xB4, 0x24, 0xF0, 0x01, 0x00, 0x00,
				0x0F, 0x29, 0xBC, 0x24, 0xE0, 0x01, 0x00, 0x00, 0x0F, 0x94, 0x85, 0x40, 0x01, 0x00, 0x00, 0xFF, 0x90, 0x20, 0x01, 0x00, 0x00 };
			const std::span<const std::uint8_t> expected = Hooks::OldGame() ? std::span<const std::uint8_t>{ kExpectedThen } : std::span<const std::uint8_t>{ kExpected };
			const std::uintptr_t from = site + 6 - expected.size();
			const bool           asKnown = std::memcmp(reinterpret_cast<const void*>(from), expected.data(), expected.size()) == 0;
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("held as seated while riding: not installed (Actor::Move's question at Fallout4.exe+{:X} {}, room {} bytes): her character controller is moved as before",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			tramp.write_call<6>(site, reinterpret_cast<std::uintptr_t>(&SeatedAskHook));  // what it calls is a vfunc: the hook calls it itself
			g_seatedHook = true;
			REX::INFO("held as seated while riding: Actor::Move's question whether she is seated (Fallout4.exe+{:X}) is answered seated while she rides, "
					  "so her character controller is held at her position as for anyone in a chair, with no physics step",
				site - base);
		}

		// ------------------------------------------------------------------ build 92: no foot placement on the ground while riding
		// Each frame, after her animation update and before her Update, the player's frame (C34FA0) calls D61FD0 (ID 2233006). It asks
		// first whether she is seated (the same ActorState question as Move's, at D61FD0+0x1A); not seated, it calls E1BE80 (ID 2236494):
		// the game's foot placement on the ground (the humanoid foot IK), which moves the actor up or down by how far its feet are from
		// the ground (her behaviour graph's m_errorOutTranslation, for actors on the foot IK ray list), and otherwise draws her location
		// toward her controller's predicted position. Seen from outside her third-person graph plays a standing animation under the
		// plugin's pose, its feet hang in the air, and it pulled her down 2-19 units a frame for up to 0.3 s after getting on, before
		// her Update (the build 86 trace's point u; never in first person, whose graph has no foot IK). Anyone really seated is skipped.
		// While she rides this question is answered "seated" too, as Move's is (build 83); otherwise the game is asked. Nothing is saved.
		// Same switch as build 83 ([Ride] HoldAsSeated).
		constexpr std::uintptr_t   kFootSeatedAskOffset = 0x1A;
		constexpr std::uintptr_t   kFootPlacementCallOffset = 0x33;  // call E1BE80, the foot placement, when the answer is "not seated"
		bool                       g_footSeatedHook{ false };
		std::atomic<std::uint32_t> g_footSeatedAnswers{ 0 };  // answered "seated" since the last ride line

		std::int32_t FootPlacementAskHook(RE::ActorState* a_state)
		{
			if (const auto player = Player(); player && a_state == static_cast<RE::ActorState*>(player) && S().riding) {
				g_footSeatedAnswers.fetch_add(1, std::memory_order_relaxed);
				return std::to_underlying(RE::SIT_SLEEP_STATE::kIsSitting);
			}
			return std::to_underlying(a_state->DoGetSitSleepState());
		}

		void InstallFootPlacementHook()
		{
			if (!Cfg().holdSeated) {
				REX::INFO("no foot placement while riding: off ([Ride] HoldAsSeated=0), the game's foot placement moves her as before");
				return;
			}
			// add rcx,128h; mov rax,[rcx]; call [rax+120h]  (rcx = her ActorState)
			static constexpr std::uint8_t kExpected[] = { 0x48, 0x81, 0xC1, 0x28, 0x01, 0x00, 0x00, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0x20, 0x01, 0x00, 0x00 };
			const std::uintptr_t fn = REL::ID(2233006).address();
			const std::uintptr_t site = Hooks::Place(2233006, kFootSeatedAskOffset, 0x28);
			const std::uintptr_t from = site + 6 - sizeof(kExpected);
			const bool           asKnown = std::memcmp(reinterpret_cast<const void*>(from), kExpected, sizeof(kExpected)) == 0 &&
			                     CallsTo(fn + (Hooks::OldGame() ? 0x41 : kFootPlacementCallOffset), REL::ID(2236494).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("no foot placement while riding: not installed (the question at Fallout4.exe+{:X} {}, room {} bytes): the game's foot placement moves her as before",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			tramp.write_call<6>(site, reinterpret_cast<std::uintptr_t>(&FootPlacementAskHook));  // a vfunc call: the hook calls it itself
			g_footSeatedHook = true;
			REX::INFO("no foot placement while riding: the question whether she is seated before the game's foot placement on the ground "
					  "(Fallout4.exe+{:X}) is answered seated while she rides, so it skips her as anyone seated; trampoline room left {} bytes",
				site - base, tramp.free_size());
		}

		// ------------------------------------------------------------------ the passenger (build 158)
		// Whoever travels with her rides along behind her: gets on when they are near while she sits on the standing bike, and off when she does
		// (Passenger.h: who, when, where they sit).
		//
		// The game decides once a frame, for everyone in the world, who is updated in the next one (DBCE90, ID 2234200): AI, movement and animation. The bike
		// and she are placed last in the frame (the player's update), so someone the game moves by itself can't sit on it. Leaving an actor out is what the
		// game itself does with one whose AI is switched off (Actor.EnableAI(false)): they stay as they are. Its question for that, whether this one is
		// updated at all (DBE080, ID 2234226, asked nowhere else), is answered no for the passenger, and nothing is set on them: no AI switch, no restraint,
		// no chair, no package. So nothing of a ride can be in a save (and she gets off before one anyway), and letting go of them is one pointer: what waits
		// for them (a line to say, something to put on, a fight) goes on where it was.
		// Build 171: the question, not (builds 158 to 170) the call that puts them on the list (DBCBD0 at +0x1A2). There are two lists: whoever follows
		// somebody near (AIProcess::followTarget) goes on one of their own, to be updated after the one they follow (DBD3A0 at +0x168), and a companion
		// always follows her. The question comes before both.
		//
		// Meanwhile they are placed as she is: their place, the 3D there (the game's own UpdateActor3DPosition), the pose on their bones, and the game's own
		// refresh of the 3D (as it does for her after her update, with the same flag 0x800: bones with a ragdoll body stay where they were put).
		// Their character controller is taken off the physics step once, as hers is (build 85), and handed back as hers is (build 84).
		constexpr std::uintptr_t   kUpdatedAskOffset = 0x54;
		using UpdatedAskFn = bool (*)(RE::Actor*);
		UpdatedAskFn               g_originalUpdatedAsk{ nullptr };
		std::atomic<std::uint32_t> g_passengerLeftOut{ 0 };

		bool UpdatedAskHook(RE::Actor* a_actor)
		{
			if (a_actor && a_actor == g_passenger.load(std::memory_order_acquire)) {
				g_passengerLeftOut.fetch_add(1, std::memory_order_release);
				return false;
			}
			return g_originalUpdatedAsk(a_actor);
		}

		void InstallPassengerHook()
		{
			if (!Cfg().passenger) {
				REX::INFO("passenger: off ([Ride] Passenger=0)");
				return;
			}
			const std::uintptr_t site = Hooks::Place(2234200, kUpdatedAskOffset, 0x61);
			const bool           asKnown = CallsTo(site, REL::ID(2234226).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("passenger: nobody rides along (the game's question at Fallout4.exe+{:X} {}, room {} bytes)", site - base,
					asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalUpdatedAsk = reinterpret_cast<UpdatedAskFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&UpdatedAskHook)));
			REX::INFO("passenger: the game's question whether an actor is updated (Fallout4.exe+{:X}) is answered no for whoever rides behind her; trampoline room left {} bytes",
				site - base, tramp.free_size());
		}

		RE::NiTransform* PassengerLocal(int a_i)
		{
			const auto& p = S().passenger;
			if (const auto fb = p.flat[a_i]) {
				return fb->node ? &fb->node->local : &fb->local;
			}
			return p.bones[a_i] ? &p.bones[a_i]->local : nullptr;
		}

		// their bones, looked up as hers are (FindPoseBones); nullptr, or what is missing for sitting like her
		const char* FindPassengerBones(RE::NiAVObject* a_root)
		{
			auto&       p = S().passenger;
			const auto& names = Cfg().boneNames;
			p.root = nullptr;
			p.bones = {};
			p.between = {};
			p.flat = {};
			for (int i = 0; i < Rider::kLTwist1; ++i) {
				const int par = Rider::DefaultParent(i);
				p.bones[i] = a_root->GetObjectByName(RE::BSFixedString(names[i].c_str()));
				if (!p.bones[i] || !p.bones[i]->parent || (par >= 0 && !FindBetween(p.bones[i], p.bones[par], p.between[i]))) {
					return "not a body like hers (other bones)";
				}
			}
			const auto length = [&](int a_bone) { return FromNi(p.bones[a_bone]->local.translate).Length(); };
			if (!Passenger::SameSize(length(Rider::kLCalf) + length(Rider::kLFoot), length(Rider::kLFore1))) {
				return "not a body like hers (another size)";
			}
			// the upper arms' twist bones and the fingers: in the bone tree, as hers; without them the arms and hands are still posed
			if (const auto tree = FindBoneTree(a_root, 0); tree && tree->bone) {
				for (int i = Rider::kLTwist1; i < Rider::kBoneCount; ++i) {
					const RE::BSFixedString name(names[i].c_str()), parent(names[Rider::DefaultParent(i)].c_str());
					for (int k = 0; k < tree->boneCount; ++k) {
						auto& fb = tree->bone[k];
						if (fb.name == name && fb.parent >= 0 && fb.parent < tree->boneCount && tree->bone[fb.parent].name == parent) {
							p.flat[i] = &fb;
							break;
						}
					}
				}
			}
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				if (const auto local = PassengerLocal(i)) {
					p.was[i] = *local;
				}
			}
			p.root = a_root;
			return nullptr;
		}

		// where a node of theirs is now, worked out down from their 3D's root, whose own place was just written (its world isn't yet)
		RE::NiTransform PassengerWorld(const RE::NiAVObject* a_node)
		{
			const auto  root = S().passenger.root;
			const auto  parent = a_node->parent;
			const bool  row = Cfg().renderTranspose;
			if (a_node == root || !parent) {
				return parent ? ComposeWorld(parent->world, a_node->local, row) : a_node->local;
			}
			return ComposeWorld(PassengerWorld(parent), a_node->local, row);
		}

		// The bones with a ragdoll body: the game's refresh leaves them where they are, so they are put in their places here, and where they were
		// is kept for the game's smoothing between frames, as its refresh does for all the others
		void PlaceBodyBones(RE::NiAVObject* a_node, const RE::NiTransform& a_parent, int a_depth = 0)
		{
			if (!a_node || a_depth > 32) {
				return;
			}
			const auto world = ComposeWorld(a_parent, a_node->local, Cfg().renderTranspose);
			if (a_node->collisionObject) {
				a_node->previousWorld = a_node->world;
				a_node->world = world;
			}
			if (const auto node = a_node->IsNode()) {
				auto& kids = node->children;
				for (decltype(kids.capacity()) i = 0; i < kids.capacity(); ++i) {
					if (auto& kid = kids[i]) {
						PlaceBodyBones(kid.get(), world, a_depth + 1);
					}
				}
			}
		}

		// their 3D worked out anew from what their bones are now: once a frame, by the game's own pass
		void RefreshPassenger()
		{
			const auto& p = S().passenger;
			const auto  com = p.bones[Rider::kCOM];
			PlaceBodyBones(com, PassengerWorld(com->parent));
			RE::NiUpdateData ud{};
			ud.flags = 0x800;  // bones with a ragdoll body stay where they are put, as in the game's refresh of her (D62410)
			p.root->Update(ud);
		}

		// her waist as she is posed this frame, or where it is when she sits still (while she is at the core's place, not on the seat)
		Passenger::Waist HerWaist(const Rider::Xf& a_bike)
		{
			const auto& pz = S().pose;
			const auto  rest = Passenger::WaistAtRest(a_bike);
			if (!pz.ok || !pz.haveWritten || Inserting()) {
				return rest;
			}
			const auto now = Passenger::WaistOf(ToXf(pz.bones[Rider::kSpine2]->world), FromNi(pz.bones[Rider::kLThigh]->world.translate), FromNi(pz.bones[Rider::kRThigh]->world.translate));
			return (now.at - rest.at).Length() < 20.0f ? now : rest;
		}

		// puts them on the bike as it is drawn this frame; false when their body can't be posed any more
		bool SeatPassenger(RE::Actor* a_who, RE::TESObjectREFR* a_bike, double a_now)
		{
			auto&       s = S();
			auto&       p = s.passenger;
			const auto& cfg = Cfg();
			const auto& pz = s.pose;
			const Mat3  R = BodyRotation(s.vehicle.RenderRotation());
			const Vec3  fwd = R.Col(1);
			p.at = ToGame(SeatPosition() - fwd * ((Passenger::kPelvis.y - cfg.pelvisModel[1]) / kUnitsPerMetre));
			a_who->SetPosition(p.at, true);
			a_who->SetHeading(std::atan2(fwd.x, fwd.y));
			// over a cell's border: into the cell they are in now, as the bike (MoveBikeToItsCell), with the same slack
			if (a_now >= p.nextCell) {
				p.nextCell = a_now + 0.5;
				std::string detail;
				const auto  from = a_who->GetParentCell();
				const auto  world = from && !from->IsInterior() ? from->worldSpace : nullptr;
				if (const char* why = CellProblem(a_who, {}, detail); why && world) {
					a_who->MoveRefToNewSpace(nullptr, world);
					++p.cells;
					std::string still;
					const bool  bad = CellProblem(a_who, {}, still) != nullptr;
					REX::INFO("passenger: moved into the cell they are in ({}: {}), move {}{}{}", why, detail, p.cells, bad ? "; still: " : "", still);
					p.nextCell = a_now + (bad ? 2.0 : 0.5);
				}
			}
			a_who->UpdateActor3DPosition();
			const auto root = a_who->Get3D();
			const auto bikeRoot = a_bike->Get3D();
			if (!root || !bikeRoot || (root != p.root && FindPassengerBones(root))) {
				return false;
			}

			Rider::Skeleton sk;
			sk.root = ToXf(PassengerWorld(p.bones[Rider::kCOM]->parent));
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				sk.parent[i] = Rider::DefaultParent(i);
				sk.local[i] = p.bones[i] || p.flat[i] ? ToXf(p.was[i]) : Rider::Xf{};
				sk.local[i].R = RestRotation(i, std::max(pz.restMode, 0));
			}
			std::array<Rider::Xf, Rider::kLTwist1> step{};
			for (int i = 0; i < Rider::kLTwist1; ++i) {  // build 182, as hers
				if (p.between[i].count) {
					step[i] = StepOf(p.between[i]);
					sk.local[i] = ExtraBones::Put(step[i], sk.local[i]);
				}
			}
			const auto     bike = ToXf(bikeRoot->world);
			Rider::Targets t;
			t.root = sk.root;
			t.bike = R;
			t.torsoUp = TorsoUp(R);
			t.pelvisLift = pz.lift * kUnitsPerMetre;
			t.extraLeanDeg = Passenger::kHerSway * (pz.lean + pz.speedLean);
			t.headYawDeg = pz.lookBack.side == 0 ? pz.headYaw : 0.0f;  // into the curve as she does, not back over the shoulder
			Passenger::Aim(t, bike, HerWaist(bike));
			Rider::Params pr;
			pr.upright = cfg.poseUpright;
			pr.headLevel = cfg.poseHeadLevel;
			pr.wristBack = cfg.poseWristBack;
			pr.ankleUp = cfg.poseAnkleUp;
			pr.ankleBack = cfg.poseAnkleBack;
			const auto r = Rider::Solve(sk, t, Passenger::Posture(pr));
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				if (const auto local = PassengerLocal(i)) {
					*local = FromXf(i < Rider::kLTwist1 && p.between[i].count ? ExtraBones::Off(step[i], r.local[i]) : r.local[i], *local);
				}
			}
			RefreshPassenger();
			++p.frames;
			p.armShort = std::max({ p.armShort, r.armReachShort[0], r.armReachShort[1] });
			p.legShort = std::max({ p.legShort, r.legReachShort[0], r.legReachShort[1] });
			return true;
		}

		std::string NameOf(RE::Actor* a_who)
		{
			const auto name = a_who ? a_who->GetDisplayFullName() : nullptr;
			return std::format("{} {:08X}", name ? name : "?", a_who ? a_who->GetFormID() : 0u);
		}

		// up, and able to sit: not dead, bleeding out or knocked down
		bool OnTheirFeet(RE::Actor* a_who)
		{
			return !a_who->IsDead(false) && a_who->lifeState == 0 && a_who->knockState == 0;
		}

		// build 157's list of who is near, for who travels with her: the nearest who can gets asked
		void LookForPassenger(double a_now)
		{
			auto&      s = S();
			auto&      p = s.passenger;
			const auto lists = RE::ProcessLists::GetSingleton();
			const auto her = Player();
			if (!g_originalUpdatedAsk || !Cfg().passenger || !Holotape::CompanionRides() || !lists || !her || a_now < std::max(p.nextLook, p.notBefore) || Inserting() || GettingOnOrOff() ||
				std::fabs(s.vehicle.SpeedMS()) > Passenger::kStandsMS) {
				return;
			}
			p.nextLook = a_now + Passenger::kLookEverySec;
			static const auto with = RE::TESForm::GetFormByID<RE::TESFaction>(0x00023C01);      // CurrentCompanionFaction: the game's own companion quest gives it
			static const auto state = RE::TESForm::GetFormByID<RE::ActorValueInfo>(0x00000344);  // FollowerState: follow, wait or go home
			static const auto follow = RE::TESForm::GetFormByID<RE::TESGlobal>(0x0002A106);      // iFollower_Com_Follow
			if (!with) {
				return;
			}
			const Vec3               at = s.vehicle.State().pos;
			RE::NiPointer<RE::Actor> best;
			RE::ActorHandle          bestHandle;
			float                    bestAway = 1e9f;
			std::string              said;
			for (const auto& handle : lists->highActorHandles) {
				const auto who = handle.get();
				if (!who || who.get() == her || !who->currentProcess || !who->Get3D() || !who->GetParentCell() || who->IsDisabled() || who->IsDeleted() || who->GetFormID() == p.noBody) {
					continue;
				}
				const Vec3     feet = ToMetres(who->data.location);
				Passenger::Who is;
				is.away = std::hypot(feet.x - at.x, feet.y - at.y);
				is.above = feet.z - (at.z - s.vehicle.StandingHeight());
				if (is.away > 12.0f) {
					continue;
				}
				is.companion = who->IsInFaction(with);
				if (!is.companion) {
					continue;
				}
				is.told = state && follow && who->GetActorValue(*state) != follow->value;
				is.up = OnTheirFeet(who.get());
				is.busy = who->DoGetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal;
				is.talks = who->IsTalking();
				is.swims = who->IsSwimming();
				is.fights = who->IsInCombat() || who->GetWeaponMagicDrawn();
				is.armor = RE::PowerArmor::ActorInPowerArmor(*who);
				if (const char* why = Passenger::WhyNot(is)) {
					said += std::format("{}{}: {}", said.empty() ? "" : "; ", NameOf(who.get()), why);
				} else if (is.away < bestAway) {
					best = who;
					bestHandle = handle;
					bestAway = is.away;
				}
			}
			if (!best) {
				if (said != p.said) {
					p.said = said;
					if (!said.empty()) {
						REX::INFO("passenger: nobody gets on ({})", said);
					}
				}
				return;
			}
			if (const char* why = FindPassengerBones(best->Get3D())) {
				p.noBody = best->GetFormID();
				REX::INFO("passenger: {} stays on foot: {}", NameOf(best.get()), why);
				return;
			}
			p.who = bestHandle;
			p.since = a_now;
			p.said.clear();
			g_passengerLeftOut.store(0, std::memory_order_relaxed);
			g_passenger.store(best.get(), std::memory_order_release);
			REX::INFO("passenger: {} gets on, {:.1f} m away", NameOf(best.get()), bestAway);
		}

		// each frame of a ride, after the bike and she are in their places
		void UpdatePassenger(RE::TESObjectREFR* a_bike, double a_now)
		{
			auto& p = S().passenger;
			if (!p.who) {
				LookForPassenger(a_now);
				return;
			}
			const auto who = p.who.get();
			if (!who || who->IsDeleted()) {
				ForgetPassenger("they are gone");
				return;
			}
			if (!p.on) {
				// The list for the frame now beginning was filled before this step (BD6850 fills it, then runs the player's update): the game
				// updates them once more. From the frame it has left them out, nothing but this moves them.
				if (g_passengerLeftOut.load(std::memory_order_acquire) == 0) {
					if (a_now - p.since > Passenger::kLetGoSec) {
						REX::WARN("passenger: the game never came to leave them alone; {} stays on foot", NameOf(who.get()));
						ForgetPassenger("not left alone");
					}
					return;
				}
				const auto proc = who->currentProcess;
				const auto cc = proc && proc->middleHigh ? proc->middleHigh->charController.get() : nullptr;
				if (!cc || !who->Get3D() || !OnTheirFeet(who.get())) {
					ForgetPassenger("not fit to get on any more");
					return;
				}
				using takeOff_t = void (*)(RE::bhkCharacterController*);
				static REL::Relocation<takeOff_t> takeOff{ REL::ID(2230963) };  // as TakeOffPhysicsStep
				takeOff(cc);
				FindPassengerBones(who->Get3D());  // how they stand now, for when they get off
				p.on = true;
				p.at = who->data.location;
				if (!SeatPassenger(who.get(), a_bike, a_now)) {
					PassengerOff("their body can't be posed", Off::kBeside);
					return;
				}
				REX::INFO("passenger: {} sits behind her (the game left them alone after {:.0f} ms)", NameOf(who.get()), (a_now - p.since) * 1000.0);
				return;
			}

			const float drift = (FromNi(who->data.location) - FromNi(p.at)).Length();
			p.drift = std::max(p.drift, drift);
			if (drift > Passenger::kTakenM * kUnitsPerMetre) {
				PassengerOff("the game moved them away", Off::kAsIs);
			} else if (!OnTheirFeet(who.get())) {
				PassengerOff("they went down", Off::kBeside);
			} else if (!Holotape::CompanionRides() && std::fabs(S().vehicle.SpeedMS()) <= Passenger::kStandsMS) {  // build 173: switched off on the tape, in the Pip-Boy on the bike: off once it stands, as they get on
				PassengerOff("companion riding switched off", Off::kBeside);
			} else if (who->IsDisabled() || !who->Get3D()) {
				PassengerOff("the game took them out of the world", Off::kAsIs);
			} else if (!SeatPassenger(who.get(), a_bike, a_now)) {
				PassengerOff("their body can't be posed any more", Off::kBeside);
			}
		}

		// a_her: where she'll stand, if she isn't there yet (build 181)
		void PassengerOff(const char* a_why, Off a_how, const Vec3* a_her)
		{
			auto&      s = S();
			auto&      p = s.passenger;
			const auto her = Player();
			if (!p.who) {
				return;
			}
			const auto  who = p.who.get();
			const bool  move = who && p.on && a_how != Off::kAsIs;
			const char* where = "as the game has them";
			if (move) {
				Vec3       spot = ToMetres(p.at);
				const Vec3 taken = a_her ? *a_her : her ? ToMetres(her->data.location) : spot;
				where = "where they sat";
				if (a_how == Off::kBeside) {
					where = FindDismountSpot(spot, &taken) ? "beside the bike" : "where they sat (no clear spot)";
				}
				who->SetPosition(ToGame(spot), true);
				// standing as they got on, so they aren't drawn sitting beside it until the game animates them again. Only on the thread that
				// places them (a save gets her off from another one: then the game's next animation does it)
				if (p.root && p.root == who->Get3D() && std::this_thread::get_id() == s.mainThread) {
					who->UpdateActor3DPosition();
					for (int i = 0; i < Rider::kBoneCount; ++i) {
						if (const auto local = PassengerLocal(i)) {
							*local = p.was[i];
						}
					}
					RefreshPassenger();
				}
			}
			// their controller back on the physics step, where they are: also if the game moved them, as for her (EndRideIfTaken)
			if (who && p.on && (move || who->Get3D())) {
				if (const auto queue = RE::TaskQueueInterface::GetSingleton()) {
					using warp_t = void (*)(RE::TaskQueueInterface*, RE::Actor*, bool);
					static REL::Relocation<warp_t> warp{ REL::ID(2229245) };  // as PutControllerWhereSheIs
					warp(queue, who.get(), true);
				}
			}
			REX::INFO("passenger: {} {} ({}), {}; {} frames, {} cell moves, moved by the game at most {:.1f} units between two of them, hands short by {:.1f}, feet {:.1f}",
				NameOf(who.get()), p.on ? "got off" : "didn't get on", a_why, where, p.frames, p.cells, p.drift, p.armShort, p.legShort);
			ForgetPassenger(nullptr);
		}

		// lets go of them without touching them: the game has them back from its next list on
		void ForgetPassenger(const char* a_why)
		{
			auto& p = S().passenger;
			g_passenger.store(nullptr, std::memory_order_release);
			if (p.who && a_why) {
				REX::INFO("passenger: let go ({})", a_why);
			}
			const auto noBody = p.noBody;
			p = {};
			p.noBody = noBody;
			p.notBefore = Platform::NowSeconds() + Passenger::kAgainSec;
		}

		// ------------------------------------------------------------------ her companions stay out of fights (build 238)
		// Those who can't ride along (dogs, robots, super mutants, or anybody she leaves standing) fall behind the bike, end up in fights without her, go down, and
		// on Survival the game sends a downed companion home once she is 143 m away (HC_ManagerScript). While she rides they neither begin nor join a fight, and
		// nobody begins one with them; from the moment she is off the bike all is as it was. (Arli)
		//
		// Two of the game's own questions are answered for them; nothing is set on anyone, so nothing of it can be in a save:
		// 1. Whoever is to be put into a fight, by whatever way (noticing an enemy, a hit, helping somebody, a script), goes through CCFD30 (ID 2231078). It first
		//    asks whether that one is unconscious (D0AAC0, ID 2231928, what Actor.SetUnconscious sets), as nobody unconscious can fight. That one asking, and none
		//    of the six others of the same question, is answered yes for her companions.
		// 2. What somebody does about another they have noticed (attack, help, warn off, flee, report: D2D5C0, ID 2232240, asked by D2D210 only) comes to nothing
		//    when one of the two is a companion of hers and the other isn't herself. Without this they would stop and stare the enemy down instead of fighting,
		//    and enemies would go for them. (The game has such a rule itself: nobody begins a fight with a companion over 57 m from her, D2C4E0.)
		// A fight one of them is in as she gets on is ended once, by what Actor.StopCombat does (ID 2251666). Whoever is after them already may go on hitting them.
		//
		// The questions come from any thread: StayOut::List only holds numbers to compare. It is filled by the player's update, four times a second.
		using CanFightAskFn = bool (*)(RE::AIProcess*);
		using NoticedFn = bool (*)(const std::byte*);
		CanFightAskFn              g_originalUnconsciousAsk{ nullptr };
		NoticedFn                  g_originalNoticed{ nullptr };
		StayOut::List              g_outOfFights;
		std::atomic<std::uint32_t> g_keptOut{ 0 }, g_letBe{ 0 };  // how often each was answered, for the log

		bool UnconsciousAskHook(RE::AIProcess* a_process)
		{
			if (g_outOfFights.HasProcess(reinterpret_cast<std::uint64_t>(a_process))) {
				g_keptOut.fetch_add(1, std::memory_order_relaxed);
				return true;
			}
			return g_originalUnconsciousAsk(a_process);
		}

		// a_knows: what one knows of another: +0x10 who, +0x14 whom (handles). True: nothing was done about it.
		bool NoticedHook(const std::byte* a_knows)
		{
			std::uint32_t both[2];
			std::memcpy(both, a_knows + 0x10, sizeof(both));
			if (g_outOfFights.Between(both[0], both[1])) {
				g_letBe.fetch_add(1, std::memory_order_relaxed);
				return true;
			}
			return g_originalNoticed(a_knows);
		}

		void InstallStayOutHooks()
		{
			if (!Cfg().companionsStayOut) {
				REX::INFO("companions: they fight as they like while she rides ([Ride] CompanionsStayOut=0)");
				return;
			}
			const std::uintptr_t ask = Hooks::Place(2231078, 0xA0, 0x9D);
			const std::uintptr_t noticed = Hooks::Place(2232232, 0x31, 0x31);
			const bool           askOk = CallsTo(ask, REL::ID(2231928).address());
			const bool           noticedOk = CallsTo(noticed, REL::ID(2232240).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!askOk || !noticedOk || tramp.free_size() < 32) {  // both or none: one alone would leave them staring at an enemy, or fighting
				REX::ERROR("companions: they fight as they like while she rides (the game's questions at Fallout4.exe+{:X} {} and +{:X} {}, room {} bytes)", ask - base,
					askOk ? "as expected" : "changed by something else", noticed - base, noticedOk ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalUnconsciousAsk = reinterpret_cast<CanFightAskFn>(tramp.write_call<5>(ask, reinterpret_cast<std::uintptr_t>(&UnconsciousAskHook)));
			g_originalNoticed = reinterpret_cast<NoticedFn>(tramp.write_call<5>(noticed, reinterpret_cast<std::uintptr_t>(&NoticedHook)));
			REX::INFO("companions: they stay out of fights while she rides (two of the game's questions, Fallout4.exe+{:X} and +{:X}, are answered for them meanwhile); trampoline room left {} bytes",
				ask - base, noticed - base, tramp.free_size());
		}

		// the ride is over, or the world is: the game's questions are its own again
		void LetCompanionsFight(const char* a_why)
		{
			auto& c = S().company;
			g_outOfFights.Clear();
			if (!c.on) {
				return;
			}
			for (const auto& [id, one] : c.who) {
				const auto& k = one.keeps;
				REX::INFO("companions: {} ({:08X}) on this ride: {:.0f} s near enough to be there, {:.0f} s of them within {:.0f} m of her, {:.0f} s not there; at most {:.0f} m away, ran up to {:.0f} km/h, "
						  "brought up by the game {} times{}{}",
					one.name, id, k.there, k.nearHer, StayOut::KeepsUp::kNearM, k.gone, k.farthest, k.runMost * 3.6f, k.brought, one.stopped > 0.0 ? "; was in a fight as she got on" : "",
					one.down ? "; went down" : "");
			}
			if (!c.who.empty()) {
				REX::INFO("companions: out of fights until now ({}); kept out {} times, nothing came of {} noticings", a_why, g_keptOut.load(), g_letBe.load());
			}
			c = {};
		}

		void UpdateCompanions(double a_now)
		{
			auto& s = S();
			auto& c = s.company;
			if (!s.riding || !g_originalNoticed) {
				if (c.on) {
					LetCompanionsFight("she is off the bike");
				}
				return;
			}
			const auto her = Player();
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!her || !lists || (c.on && a_now < c.next)) {
				return;
			}
			if (!c.on) {
				c = {};
				c.on = true;
				g_keptOut.store(0);
				g_letBe.store(0);
				auto handle = her->GetHandle();
				g_outOfFights.Her(handle.get_handle());
			}
			c.next = a_now + StayOut::kLookSec;
			const auto& at = her->data.location;
			int         n = 0;
			for (const auto& handle : lists->highActorHandles) {
				const auto who = handle.get();
				if (n >= StayOut::kMost) {
					break;
				}
				// the game's mark for whoever travels with her (Actor.SetPlayerTeammate): Dogmeat, all companions, some during a quest. Not one who has turned on her.
				if (!who || who.get() == her || !who->currentProcess || who->IsDead(false) || !(who->niFlags.flags >> 26 & 1) || who->GetHostileToActor(her)) {
					continue;
				}
				g_outOfFights.Set(n++, reinterpret_cast<std::uint64_t>(who->currentProcess), RE::ActorHandle(handle).get_handle());
				const bool fresh = !c.who.contains(who->GetFormID());
				auto&      one = c.who[who->GetFormID()];
				const bool fights = who->IsInCombat();
				if (fresh) {
					one.name = NameOf(who.get());
					REX::INFO("companions: {} ({:08X}), {:.0f} m away, stays out of fights while she rides", one.name, who->GetFormID(), at.GetDistance(who->data.location) / kUnitsPerMetre);
				}
				if (fights && one.stopped == 0.0) {
					using stop_t = void (*)(void*, std::uint32_t, RE::Actor*);
					static REL::Relocation<stop_t> stop{ REL::ID(2251666) };  // what Actor.StopCombat does; its first two are the script's, not used
					stop(nullptr, 0, who.get());
					one.stopped = a_now;
					REX::INFO("companions: {} was in a fight: told to stop", one.name);
				} else if (one.stopped > 0.0 && !one.told && (!fights || a_now - one.stopped > 5.0)) {
					one.told = true;
					if (fights) {
						REX::WARN("companions: {} still fights 5 s after being told to stop", one.name);
					} else {
						REX::INFO("companions: {} is out of it after {:.1f} s", one.name, a_now - one.stopped);
					}
				}
				if (const bool down = !OnTheirFeet(who.get()); down != one.isDown) {
					one.isDown = down;
					one.down |= down;
					REX::INFO("companions: {} {}, {:.0f} m from her", one.name, down ? "is down" : "is up again", at.GetDistance(who->data.location) / kUnitsPerMetre);
				}
				if (who.get() == g_passenger.load(std::memory_order_acquire)) {
					continue;  // sits behind her
				}
				const auto  feet = who->data.location;
				const float away = at.GetDistance(feet) / kUnitsPerMetre;
				if (one.keeps.Look(a_now, feet.x / kUnitsPerMetre, feet.y / kUnitsPerMetre, feet.z / kUnitsPerMetre, away) && c.lines < 300) {
					++c.lines;
					REX::INFO("companions: {} was brought up by the game, from {:.0f} m away to {:.0f} m; she rides {:.0f} km/h", one.name, one.keeps.from, away, s.vehicle.SpeedMS() * 3.6f);
				}
				if (Cfg().testTools && a_now >= one.next && c.lines < 300) {  // what build 239, keeping up, is to be made from
					one.next = a_now + 3.0;
					++c.lines;
					REX::INFO("companions: {} {:.0f} m away, going {:.0f} km/h{}{}; she rides {:.0f} km/h and the game takes her for {:.0f} km/h", one.name, away, one.keeps.run * 3.6f,
						fights ? ", fighting" : "", who->GetWeaponMagicDrawn() ? ", weapon out" : "", s.vehicle.SpeedMS() * 3.6f, her->DoGetMovementSpeed() / kUnitsPerMetre * 3.6f);
				}
			}
			for (; n < StayOut::kMost; ++n) {
				g_outOfFights.Set(n, 0, 0);
			}
		}

		// ------------------------------------------------------------------ build 99: the camera's question whether it is inside her
		// The camera states (third person right after its own collision step, at 102F6A0+0xC06; also first person, furniture and two
		// others) call 10291F0 (ID 2248393) with the game's own camera spot. For a camera target sitting in no furniture it asks
		// 81DD40 (ID 2214660; its only call, at +0x188) whether a sphere of fCameraCasterTargetSize (8 units) at that spot touches the
		// target's character controller. If it does, curPlayerVisible (PlayerCamera+0x184) is set to 0 and she becomes the camera's
		// collided actor, faded out by her AI process until the answer has been "no" for fMinTimeInvisible (0.05 s). Anyone sitting
		// in furniture is never asked (curPlayerVisible 1). While she rides, the camera drawn is the plugin's, behind her; the game's
		// own spot (its closest zoom, its own collision) isn't drawn, and it came inside her controller now and then (PROGRESS.md,
		// Engine research, the camera bullet's "The three rare hides"). So while she rides with the plugin's camera the answer for
		// her is "no", as for anyone in a chair. The game's own test still runs, for the ride line's count. Nothing is written or saved.
		constexpr std::uintptr_t   kFadeInsideAskOffset = 0x188;
		bool                       g_fadeAskHook{ false };
		std::atomic<std::uint32_t> g_fadeAsks{ 0 }, g_fadeAsksInside{ 0 };  // answered "no" since the last ride line; of those, inside by the game's test
		using FadeInsideAskFn = bool (*)(RE::TESObjectREFR*, const RE::NiPoint3*, float, float);
		FadeInsideAskFn g_originalFadeInsideAsk{ nullptr };

		bool FadeInsideAskHook(RE::TESObjectREFR* a_target, const RE::NiPoint3* a_spot, float a_radius, float a_height)
		{
			const bool inside = g_originalFadeInsideAsk(a_target, a_spot, a_radius, a_height);
			if (const auto player = Player(); player && a_target == player && S().riding && Cfg().camEnabled && Cfg().camOverridePosition) {
				g_fadeAsks.fetch_add(1, std::memory_order_relaxed);
				if (inside) {
					g_fadeAsksInside.fetch_add(1, std::memory_order_relaxed);
				}
				return false;
			}
			return inside;
		}

		void InstallFadeInsideAskHook()
		{
			const std::uintptr_t site = Hooks::Place(2248393, kFadeInsideAskOffset, 0x180);
			const bool           asKnown = CallsTo(site, REL::ID(2214660).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {  // the call takes 14 bytes there
				REX::ERROR("no fading by the game's own camera while riding: not installed (the question at Fallout4.exe+{:X} {}, room {} bytes): "
						   "the game fades her when its own camera spot, not the one drawn, is inside her",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalFadeInsideAsk = reinterpret_cast<FadeInsideAskFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&FadeInsideAskHook)));
			g_fadeAskHook = true;
			REX::INFO("no fading by the game's own camera while riding: the camera's question whether its spot is inside her (Fallout4.exe+{:X}) "
					  "is answered no while she rides with the riding camera, as for anyone sitting in furniture; trampoline room left {} bytes",
				site - base, tramp.free_size());
		}

		// ------------------------------------------------------------------ build 172: no "Command" while riding
		// The HUD shows one of two prompts for what she looks at: the ordinary one (A256B0, ID 2222145), or for somebody who takes her orders "Command"
		// (A25230, ID 2222143). With activating switched off, as while riding (BlockPipboy), the ordinary one stays away: A25C30 asks the switch (1668D20
		// with 2). The other never asks it, though the button does nothing then (DDF390 asks), so a companion's "Command" showed on the bike, with Piper
		// on the seat right before the camera. Its question whether this one takes her orders (C93440, ID 2230148; only this call of the 14) is answered
		// no while she rides: then it's somebody like anyone else to the HUD, and the ordinary prompt's own check hides that. Nothing is written or saved.
		constexpr std::uintptr_t kTakesOrdersAskOffset = 0x56;
		using TakesOrdersFn = bool (*)(RE::Actor*, bool);
		TakesOrdersFn g_originalTakesOrders{ nullptr };

		bool TakesOrdersAskHook(RE::Actor* a_who, bool a_also)
		{
			return !S().riding && g_originalTakesOrders(a_who, a_also);
		}

		void InstallNoCommandPromptHook()
		{
			const std::uintptr_t site = Hooks::Place(2222143, kTakesOrdersAskOffset, 0x43);  // in 1.10.163 the question is a function of its own
			const bool           asKnown = CallsTo(site, REL::ID(2230148).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("no \"Command\" prompt while riding: not installed (the question at Fallout4.exe+{:X} {}, room {} bytes): looking at a companion shows it",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalTakesOrders = reinterpret_cast<TakesOrdersFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&TakesOrdersAskHook)));
			REX::INFO("no \"Command\" prompt while riding: the HUD's question whether a companion takes orders (Fallout4.exe+{:X}) is answered no meanwhile; trampoline room left {} bytes",
				site - base, tramp.free_size());
		}

		// ------------------------------------------------------------------ build 178: the game's automatic doors while riding
		// Such a door (Diamond City's gate, Vault 81, caves; 24 outdoors) asks, as she comes within its 5 m, whether activating is switched on (1668D20 with 2, in
		// 46BF80, ID 2198702), and does nothing if not. Riding switches activating off (BlockPipboy, since build 46), so on the bike all of them were dead, and she
		// rode through their markers into the closed ends behind: past Vault 81's (build 177 Test 1), into the cave by Red Rocket (builds 58 and 66), and up Diamond
		// City's ramp into the box around the stadium (DiamondCityPlayerFallTrigger02), whose script fast travels whoever gets in there to the city, the bike staying behind.
		// Now this one question is answered yes while she rides, and the doors take her where they take anybody on foot; LeaveBikeAtDoor parks the bike. Asked
		// only as she comes within such a door's 10 and 5 m or leaves them. Nothing is written or saved.
		constexpr std::uintptr_t kAutoDoorAskOffset = 0xC2;
		using AutoDoorAskFn = bool (*)(const RE::BSInputEnableManager*, std::uint32_t);
		AutoDoorAskFn g_originalAutoDoorAsk{ nullptr };

		bool AutoDoorAskHook(const RE::BSInputEnableManager* a_controls, std::uint32_t a_which)
		{
			const bool on = g_originalAutoDoorAsk(a_controls, a_which);
			if (!on && S().riding) {
				REX::INFO("automatic door: near one while riding; it asks whether activating is on: yes, as on foot");
				return true;
			}
			return on;
		}

		void InstallAutoDoorAskHook()
		{
			const std::uintptr_t site = Hooks::Place(2198702, kAutoDoorAskOffset, 0xC2);
			const bool           asKnown = CallsTo(site, REL::ID(2268249).address());
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("automatic doors while riding: not installed (the question at Fallout4.exe+{:X} {}, room {} bytes): on the bike they do nothing",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_originalAutoDoorAsk = reinterpret_cast<AutoDoorAskFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&AutoDoorAskHook)));
			REX::INFO("automatic doors while riding: their question whether activating is on (Fallout4.exe+{:X}) is answered yes meanwhile; trampoline room left {} bytes", site - base, tramp.free_size());
		}

		// ------------------------------------------------------------------ build 90: the look put on after the drawing
		// The game's frame function (C339D0, ID 2228917) wakes the job threads (the player's update among them), draws the frame on
		// the main thread, then waits for the job threads (BD51C0, ID 2227538, called at +0xCEB). After that wait the main thread
		// is alone and nothing is drawn until the next frame: the bike's look is put on there (CRASHES.md crash 3, "Where in the
		// frame a look change is safe"). The game's task queue and F4SE's tasks run while the main thread draws in normal play: after
		// the world, as the player's update does, while it finishes the frame ("Where the player's update sits in the frame").
		constexpr std::uintptr_t kFrameWaitOffset = 0xCEB;
		using FrameWaitFn = void (*)();
		FrameWaitFn g_originalFrameWait{ nullptr };
		FrameWaitFn g_gamesFrameWait{ nullptr };  // only with another mod's call in between

		// Build 248: another mod may have put a call of its own there before us (Afterglow does: a small thing of its own, then the game's wait). Then that
		// one is called, as it expects, and the game's wait after it: it keeps a flag of its own whether there is anything to wait for, so once the other has
		// waited it returns at once. So the job threads have come to an end here whatever the other mod does.
		void AfterFrameWaitHook()
		{
			g_originalFrameWait();
			if (g_gamesFrameWait) {
				g_gamesFrameWait();
			}
			PutOnPendingLook();
		}

		void InstallLookAfterDrawing()
		{
			const std::uintptr_t site = Hooks::Place(2228917, kFrameWaitOffset, 0x6FB);
			const std::uintptr_t wait = REL::ID(2227538).address();
			const std::uintptr_t other = Hooks::CallOfAnotherMod(site);
			const bool           asKnown = other || CallsTo(site, wait);
			auto&                tramp = REL::GetTrampoline();
			const auto           base = REX::FModule::GetExecutingModule().GetBaseAddress();
			if (!asKnown || tramp.free_size() < 16) {
				REX::ERROR("bike look: the moment after the drawing not taken (the frame's wait for the job threads at Fallout4.exe+{:X} {}, room {} bytes): the look is put on in the player's update, as up to build 89",
					site - base, asKnown ? "as expected" : "changed by something else", tramp.free_size());
				return;
			}
			g_gamesFrameWait = other ? reinterpret_cast<FrameWaitFn>(wait) : nullptr;
			if (other) {
				REX::INFO("bike look: the frame's wait for the job threads is called by way of {} here, which is kept: ours comes after it", Hooks::ModNameAt(other));
			}
			g_originalFrameWait = reinterpret_cast<FrameWaitFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&AfterFrameWaitHook)));
			g_lookAfterDrawing = true;
			REX::INFO("bike look: put on by the game's main thread right after the frame's drawing, once it has waited for the job threads (Fallout4.exe+{:X})", site - base);
		}

		// a transform after its parent's (Rider::Skeleton's order)
		Rider::Xf Then(const Rider::Xf& a_parent, const Rider::Xf& a_local)
		{
			Rider::Xf w;
			w.R = a_parent.R * a_local.R;
			w.t = a_parent.t + a_parent.R * (a_local.t * a_parent.s);
			w.s = a_parent.s * a_local.s;
			return w;
		}

		// the turn as the game stores it for a quaternion (FirstPersonState::Update writes the camera root so)
		Mat3 StoredTurn(const RE::NiQuaternion& a_q) { return Quat{ a_q.w, a_q.x, a_q.y, a_q.z }.ToMat3().Transposed(); }

		// a bone's turn standing, from the riding pose's rest table (as ApplyRiderPose reads it)
		Mat3 RestTurn(int a_bone, int a_mode)
		{
			Mat3 m;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					m.m[r][c] = Rider::kRestRot[a_bone][a_mode == 0 ? r * 3 + c : c * 3 + r];
				}
			}
			return m;
		}

		float TurnAngleDeg(const Mat3& a_R)
		{
			return std::acos(std::clamp((a_R.m[0][0] + a_R.m[1][1] + a_R.m[2][2] - 1.0f) * 0.5f, -1.0f, 1.0f)) * 57.29578f;
		}

		// ------------------------------------------------------------------ build 80: her first-person arms on the grips

		// the bones written (the arms, their twist bones, the fingers) and the ones above them that are only read (COM to the chest)
		bool FpArmWritten(int a_i) { return (a_i >= Rider::kLCollar && a_i <= Rider::kRHand) || a_i >= Rider::kLTwist1; }
		bool FpArmRead(int a_i) { return a_i == Rider::kCOM || a_i == Rider::kSpine1 || a_i == Rider::kSpine2 || a_i == Rider::kChest; }

		// a first-person bone's local and world transforms: its node's if it has one, else its tree entry's (as PoseLocal)
		RE::NiTransform* FpLocal(const FirstPersonRide::ArmBone& a_b)
		{
			if (a_b.flat) {
				return a_b.flat->node ? &a_b.flat->node->local : &a_b.flat->local;
			}
			return a_b.node ? &a_b.node->local : nullptr;
		}

		const RE::NiTransform* FpWorld(const FirstPersonRide::ArmBone& a_b)
		{
			if (a_b.flat) {
				return a_b.flat->node ? &a_b.flat->node->world : &a_b.flat->world;
			}
			return a_b.node ? &a_b.node->world : nullptr;
		}

		// her body's bone in the world as posed this frame (ApplyRiderPose sets a tree entry and its node alike)
		const RE::NiTransform* BodyBoneWorld(int a_i)
		{
			const auto& pz = S().pose;
			if (const auto fb = pz.flat[a_i]) {
				return fb->node ? &fb->node->world : &fb->world;
			}
			return pz.bones[a_i] ? &pz.bones[a_i]->world : nullptr;
		}

		// a child node of a_parent by its name, read from the nodes themselves (the game isn't asked)
		RE::NiAVObject* ChildNamed(RE::NiAVObject* a_parent, const RE::BSFixedString& a_name)
		{
			if (const auto node = a_parent ? a_parent->IsNode() : nullptr) {
				auto& kids = node->children;
				for (decltype(kids.capacity()) i = 0; i < kids.capacity(); ++i) {
					if (kids[i] && kids[i]->name == a_name) {
						return kids[i].get();
					}
				}
			}
			return nullptr;
		}

		// Build 80c: her first-person skeleton's bone tree, if it is kept in one. The "Root" bone the view is moved by is then the tree
		// itself, and every bone under it is an entry of it (111 in her first-person skeleton, all of skeleton.nif's bones under Root);
		// the bones right under Root (COM, Camera, ...) are its top entries, placed under the tree. A bone something needed as a node (the
		// Camera, the chains down to PipboyBone and to the right hand) has one, made by the tree and hung on its parent bone's node, a
		// top one on the tree itself (ID 2270070). Build 80 found this tree but wanted a "Root" entry above COM, which it hasn't; 80b
		// looked for a tree above Root (logs\phase5_build80_test1.log, logs\phase5_build80b_test1.log).
		RE::BSFlattenedBoneTree* FpSkeletonTree()
		{
			static const std::uintptr_t vt = REL::Relocation<std::uintptr_t>{ RE::VTABLE::BSFlattenedBoneTree[0] }.address();
			const auto                  r = S().fp.rootBone;
			return r && *reinterpret_cast<const std::uintptr_t*>(r) == vt ? static_cast<RE::BSFlattenedBoneTree*>(r) : nullptr;
		}

		// the arm bones found are still this body's (found on it, and its bone tree neither replaced nor grown since). Only on a
		// body that is still hers (Get3D(true)).
		bool FpArmsCurrent()
		{
			const auto& fp = S().fp;
			if (!fp.armsFor || fp.armsFor != fp.body || !fp.rootBone) {
				return false;
			}
			const auto tree = FpSkeletonTree();
			return tree == fp.armTree && (!tree || (tree->bone == fp.armTreeBones && tree->boneCount == fp.armTreeCount));
		}

		// Her first-person arm bones, found as her body's fingers are: in her skeleton's bone tree if it is kept in one (the Root bone is
		// the tree), never by asking the game for them by name (that makes a node for each); if her skeleton is nodes, each among the
		// child nodes of the bone it hangs on. Each must hang on the bone it hangs on in her body's skeleton, from Root down.
		// Logged once a body, with what her first-person skeleton turned out to be.
		bool FindFirstPersonArms()
		{
			auto& fp = S().fp;
			if (FpArmsCurrent()) {
				return fp.armsOk;
			}
			const auto tree = FpSkeletonTree();
			fp.armsFor = fp.body;
			fp.armTree = tree;
			fp.armTreeBones = tree ? tree->bone : nullptr;
			fp.armTreeCount = tree ? tree->boneCount : 0;
			fp.armsOk = fp.armsWrote = false;
			fp.armCount = 0;
			for (auto& b : fp.arm) {
				b = {};
			}
			const auto& cfg = Cfg();
			std::string missing, firstMiss;
			int         withNode = 0;
			bool        ok = true;
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				if (!FpArmRead(i) && !FpArmWritten(i)) {
					continue;
				}
				auto&     b = fp.arm[i];
				const int par = Rider::DefaultParent(i);
				b.parent = par;
				const RE::BSFixedString nm(cfg.boneNames[i].c_str());
				if (tree) {
					// COM is a top entry (on the tree, which is Root); every other bone hangs on the entry found for its parent
					const RE::BSFlattenedBoneTree::FlattenedBone* want = par < 0 ? nullptr : fp.arm[par].flat;
					for (int k = 0; tree->bone && (par < 0 || want) && k < tree->boneCount && !b.flat; ++k) {
						auto&      e = tree->bone[k];
						const bool on = par < 0 ? e.parent < 0 : e.parent >= 0 && e.parent < tree->boneCount && &tree->bone[e.parent] == want;
						if (e.name == nm && on) {
							b.flat = &e;
							withNode += e.node ? 1 : 0;
						}
					}
				} else {
					b.node = ChildNamed(par < 0 ? fp.rootBone : fp.arm[par].node, nm);
				}
				if (b.flat || b.node) {
					fp.armCount += FpArmWritten(i) ? 1 : 0;
					continue;
				}
				missing += " " + cfg.boneNames[i];
				if (i < Rider::kLTwist1 && firstMiss.empty()) {
					// what is there instead (reads only), so the log says why
					const auto parName = par < 0 ? std::string("Root") : cfg.boneNames[par];
					if (tree) {
						std::string named;
						for (int k = 0; tree->bone && k < tree->boneCount; ++k) {
							const auto& e = tree->bone[k];
							if (e.name == nm) {
								named += std::format(" bone {} on \"{}\"", k, e.parent >= 0 && e.parent < tree->boneCount ? tree->bone[e.parent].name.c_str() : "the tree");
							}
						}
						firstMiss = std::format("{} on {}: {}", cfg.boneNames[i], parName, named.empty() ? "no bone of that name in the tree" : "the tree has" + named);
					} else {
						std::string kids;
						const auto  pn = par < 0 ? fp.rootBone : fp.arm[par].node;
						if (const auto node = pn ? pn->IsNode() : nullptr) {
							int n = 0;
							for (decltype(node->children.capacity()) k = 0; k < node->children.capacity() && n < 10; ++k) {
								if (const auto& c = node->children[k]) {
									kids += std::format(" \"{}\"", c->name.c_str());
									++n;
								}
							}
						}
						firstMiss = std::format("{} on {}: {} has{}", cfg.boneNames[i], parName, parName, kids.empty() ? " no child nodes" : kids);
					}
				}
				ok = ok && i >= Rider::kLTwist1;  // a twist bone or finger may be missing (it stays the game's), the rest not
			}
			// build 80d: her bones' places are worked out in the tree's order, as the game's own pass does: each bone after the one it hangs on
			bool parentsFirst = true;
			for (int k = 0; tree && tree->bone && k < tree->boneCount; ++k) {
				parentsFirst = parentsFirst && tree->bone[k].parent < k;
			}
			ok = ok && parentsFirst;
			fp.armsOk = ok;
			// what her first-person skeleton is (reads only), and any other bone tree under her first-person body
			const auto  rp = fp.rootBone ? fp.rootBone->parent : nullptr;
			std::string about = std::format("her skeleton's \"Root\", on \"{}\", is {}", rp ? rp->name.c_str() : "-",
				tree ? std::format("a bone tree of {} bones, {} of those found with a node of their own", tree->boneCount, withNode) : std::string("a node: her skeleton is nodes"));
			if (const auto other = FindBoneTree(fp.body, 0); other && other != tree) {
				about += std::format("; another bone tree under her first-person body: \"{}\" on \"{}\", {} bones", other->name.c_str(),
					other->parent ? other->parent->name.c_str() : "-", other->boneCount);
			}
			if (!parentsFirst) {
				about += "; its bones are NOT each after the one they hang on";
			}
			if (ok) {
				REX::INFO("first person: her arms found on her first-person body ({}): {} bones are put where her body's are{}{}", about, fp.armCount,
					missing.empty() ? "" : "; not found, left to the game:", missing);
			} else {
				REX::WARN("first person: her first-person arms aren't as expected ({}; first: {}; not found:{}): they stay the game's own", about, firstMiss, missing);
			}
			return ok;
		}

		// Build 80d: the places in the world of her first-person skeleton's bones, worked out from the Root bone (its place already
		// written by PlaceFirstPersonView) as the game's own pass over a bone tree does (ID 2270082: in the tree's order, each bone from
		// its parent's place, a top one from the tree's, which is the Root bone), with the arms as just written. A bone with a node of its
		// own goes by the node's local and puts the node there too, and what hangs on the node that isn't a bone of the tree (as a model
		// on PipboyBone) goes with it. The Camera bone and what is under it are left as PlaceFirstPersonView put them. Without a bone tree,
		// the nodes under the Root bone, but for the Camera bone's. Nothing in the game works these out again before drawing (80c's log):
		// her body's pose and the view's two bones are written the same way.
		void FpBonePlaces()
		{
			auto&      fp = S().fp;
			const bool row = Cfg().renderTranspose;
			fp.placesDone = fp.placesHung = 0;
			const auto tree = fp.armTree;
			if (!tree) {
				if (const auto root = fp.rootBone ? fp.rootBone->IsNode() : nullptr) {
					for (decltype(root->children.capacity()) i = 0; i < root->children.capacity(); ++i) {
						if (const auto& kid = root->children[i]; kid && kid.get() != fp.camBone) {
							PropagateWorld(kid.get(), root->world, row);
							++fp.placesDone;
						}
					}
				}
				return;
			}
			if (!tree->bone || tree->boneCount <= 0) {
				return;
			}
			const int                    n = tree->boneCount;
			std::vector<RE::NiAVObject*> nodes;  // the bones' own nodes, to tell them from what hangs on them
			nodes.reserve(32);
			for (int k = 0; k < n; ++k) {
				if (tree->bone[k].node) {
					nodes.push_back(tree->bone[k].node.get());
				}
			}
			std::sort(nodes.begin(), nodes.end());
			std::vector<std::uint8_t> skip(static_cast<std::size_t>(n), 0);
			for (int k = 0; k < n; ++k) {
				auto&      e = tree->bone[k];
				const auto node = e.node.get();
				skip[k] = node == fp.camBone || (e.parent >= 0 && skip[e.parent]);  // FindFirstPersonArms checked parent < k
				if (skip[k]) {
					continue;
				}
				e.world = ComposeWorld(e.parent < 0 ? tree->world : tree->bone[e.parent].world, node ? node->local : e.local, row);
				++fp.placesDone;
				if (!node) {
					continue;
				}
				node->world = e.world;
				if (const auto nn = node->IsNode()) {
					for (decltype(nn->children.capacity()) i = 0; i < nn->children.capacity(); ++i) {
						if (const auto& kid = nn->children[i]; kid && !std::binary_search(nodes.begin(), nodes.end(), kid.get())) {
							PropagateWorld(kid.get(), e.world, row);
							++fp.placesHung;
						}
					}
				}
			}
		}

		// Her first-person arms where her body's arms are this frame, on the grips: each bone put where her body's bone is, from its
		// first-person parent as placed this frame; then the places of her first-person bones worked out from there (FpBonePlaces).
		// a_rootW: the Root bone as just placed. a_from: her position. Her first-person body's places are from it (her position is its
		// origin, the world's axes: the view's node stands about 121 units above it), her body's in the world's own; build 80 put her
		// first-person arms at her body's bones' places as they are, so about 107000 units away, and only wrote their local transforms,
		// thinking the game would work their places out again before drawing; it doesn't (80c's log).
		void PoseFirstPersonArms(const Rider::Xf& a_rootW, const Vec3& a_from)
		{
			auto&       fp = S().fp;
			const auto& pz = S().pose;
			fp.armsWrote = false;
			if (!Cfg().fpArms || !pz.ok || !pz.haveWritten || !FindFirstPersonArms()) {
				return;
			}
			std::array<Rider::Xf, Rider::kBoneCount> w{};  // first-person bones in the world after this update
			std::array<bool, Rider::kBoneCount>      have{};
			int                                      byGame = 0;
			for (int i = 0; i < Rider::kBoneCount; ++i) {
				auto&      b = fp.arm[i];
				const auto local = FpLocal(b);
				if (!local || (b.parent >= 0 && !have[b.parent])) {
					continue;
				}
				const Rider::Xf pw = b.parent < 0 ? a_rootW : w[b.parent];
				const auto      body = FpArmWritten(i) ? BodyBoneWorld(i) : nullptr;
				if (!body) {
					w[i] = Then(pw, ToXf(*local));  // only read (or her body has no such bone: it stays the game's)
					have[i] = true;
					continue;
				}
				if (b.saved) {
					byGame += SameTransform(*local, b.wrote) ? 0 : 1;  // reads only: did the game's animation set it since?
				} else {
					b.local0 = *local;
					b.saved = true;
				}
				Rider::Xf t = ToXf(*body);
				t.t = t.t - a_from;  // build 80d
				const float ps = pw.s != 0.0f ? pw.s : 1.0f;
				Rider::Xf   l;
				l.R = pw.R.Transposed() * t.R;
				l.t = pw.R.Transposed() * (t.t - pw.t) * (1.0f / ps);
				l.s = t.s / ps;
				*local = FromXf(l, *local);
				b.wrote = *local;
				w[i] = t;
				have[i] = true;
			}
			FpBonePlaces();  // build 80d
			for (int side = 0; side < 2; ++side) {
				const auto& h = w[side == 0 ? Rider::kLHand : Rider::kRHand].t;
				fp.wroteHand[side] = { h.x, h.y, h.z };
			}
			fp.armsWrote = true;
			++fp.armsPosed;
			fp.armsByGame = std::max(fp.armsByGame, byGame);
		}

		// Leaving the view at her eyes: the arm bones the game doesn't animate (still as last written: nothing changed them since) go
		// back to how they were; the ones it animates are its own again already. Another body's aren't touched (it may be gone).
		void PutFirstPersonArmsBack(bool a_sameBody)
		{
			auto& fp = S().fp;
			int   back = 0, game = 0;
			if (a_sameBody && FpArmsCurrent()) {
				for (auto& b : fp.arm) {
					const auto local = b.saved ? FpLocal(b) : nullptr;
					if (!local) {
						continue;
					}
					if (SameTransform(*local, b.wrote)) {
						*local = b.local0;
						++back;
					} else {
						++game;
					}
				}
			}
			if (back + game > 0) {
				REX::INFO("first person: her arms are the game's again ({} bones its animation sets, {} put back as they were)", game, back);
			}
			fp.armsFor = nullptr;  // found again next time
			fp.armTree = nullptr;
			fp.armTreeBones = nullptr;
			fp.armTreeCount = 0;
			for (auto& b : fp.arm) {
				b = {};
			}
			fp.armsOk = fp.armsWrote = false;
			g_armsOnBike.store(false, std::memory_order_relaxed);  // build 239
		}

		// ------------------------------------------------------------------ build 80e: the handlebar seen with her arms
		// The game draws her first-person body after the world, over it (build 80d Run 1), so the bike's grips can't hide her fingers
		// where they go round them and she seems to hold air in front of the grips. A copy of the bike's handlebar
		// (Meshes\Roadworthy\Motorcycle_Handlebar1st.nif, cut from the bike's mesh by tools\nifsplit\make_handlebar1st.py: the grips
		// and everything of the bike that can be seen in front of them from her eyes, which is the whole handlebar) hangs on her
		// first-person body while her first-person arms are on the grips. It is placed each frame where the bike's fork is, seen from
		// her position as her first-person body is, and wears the fork's material file, so it is drawn in the same pass as her hands,
		// over the bike's own handlebar in the same place, and her hands and the grips hide each other as they should. A workaround
		// agreed with Arli (the risks: a doubled handlebar if it were off; a difference of light between it and the rest of the bike;
		// one left floating if it weren't taken off). It is taken off when the view leaves her eyes, when she gets off, before a save
		// is loaded and when her first-person body changes; the body it hangs on is held until then, so the copy is always taken off
		// that one. It is the only thing hung on her body, and nothing of it is in the save.
		namespace Handlebar1st
		{
			constexpr const char* kModel = "Roadworthy\\Motorcycle_Handlebar1st.nif";

			// The model as the game makes a model of its own from what its model database holds (434C70; the debris, 76C390): the
			// database's root copied with a cloning process set up as the game sets it up, the process's two tables let go after,
			// and the database's handle let go. The copy is its own; the database's stays as read.
			RE::NiPointer<RE::NiNode> Load()
			{
				RE::BSModelDB::Handle             held = nullptr;
				RE::BSModelDB::DBTraits::ArgsType args{};  // as the pieces' models (build 71), but its root is left a plain node: it hangs under her body
				args.prepareAfterLoad = args.performProcess = args.loadTextures = 1;
				if (RE::BSModelDB::Demand(kModel, held, args) != RE::BSResource::ErrorCode::kNone || !held) {
					return {};
				}
				RE::NiPointer<RE::NiNode> out;
				if (const auto from = *reinterpret_cast<RE::NiNode* const*>(static_cast<const std::byte*>(held) + 0x20)) {  // the model's root (434C70)
					using clone_t = RE::NiObject* (*)(RE::NiObject*, void*);
					using drop_t = void (*)(void*);
					static REL::Relocation<clone_t>        clone{ REL::ID(2269855) };       // 16BAE00: CreateClone, then ProcessClone
					static REL::Relocation<drop_t>         dropCopies{ REL::ID(2193874) };  // 33E8F0: the table of what was copied, let go
					static REL::Relocation<drop_t>         dropDone{ REL::ID(2193875) };    // 33E9A0: the table of what was gone through, let go
					static REL::Relocation<std::uintptr_t> endCopies{ REL::ID(2661450) }, endDone{ REL::ID(2661449) };  // the tables' end marks
					static REL::Relocation<std::uint32_t*> copyType{ REL::ID(2703475) };
					static REL::Relocation<char*>          appendChar{ REL::ID(2666440) };
					static_assert(sizeof(RE::NiCloningProcess) == 0x78 && offsetof(RE::NiCloningProcess, processMap) == 0x30 &&
					              offsetof(RE::NiCloningProcess, copyType) == 0x60 && offsetof(RE::NiCloningProcess, appendChar) == 0x64 &&
					              offsetof(RE::NiCloningProcess, scale) == 0x68);
					alignas(16) std::array<std::byte, 0x78> proc{};  // two empty tables (no slots, no entries) with their end marks, and:
					const auto put = [&](std::size_t a_at, const auto& a_v) { std::memcpy(proc.data() + a_at, &a_v, sizeof(a_v)); };
					put(0x18, endCopies.address());
					put(0x48, endDone.address());
					put(0x60, *copyType);
					put(0x64, *appendChar);
					put(0x68, std::array<float, 3>{ 1.0f, 1.0f, 1.0f });  // scale
					const auto made = clone(from, proc.data());
					out.reset(made ? made->IsNode() : nullptr);
					if (made && !out) {
						const RE::NiPointer<RE::NiObject> drop{ made };  // not a node: let go
					}
					dropDone(proc.data() + 0x38);
					dropCopies(proc.data() + 0x08);
				}
				Pieces::LetGoOf(held);  // build 218: one function for both places
				return out;
			}

			// takes it off the body it hangs on, and lets it go
			void TakeOff(const char* a_why)
			{
				auto& fp = S().fp;
				if (!fp.bars && !fp.barsOn) {
					return;
				}
				const auto on = fp.barsOn ? fp.barsOn->IsNode() : nullptr;
				const bool hung = on && fp.bars && fp.bars->parent == on;
				if (hung) {
					on->DetachChild(fp.bars.get());
				}
				REX::INFO("first person: the handlebar's copy taken off{} ({})", hung ? " her first-person body" : ", it hung on nothing", a_why);
				fp.bars.reset();
				fp.barsOn.reset();
				fp.barsShape = nullptr;
				fp.barsWears = nullptr;
				fp.barsFor = nullptr;
				fp.barsHaveLast = fp.barsWrote = false;
			}

			// puts the fork's material file on it; a_how: when (for the log)
			void Wear(const char* a_file, const char* a_how)
			{
				auto&      fp = S().fp;
				int        third = 0;
				const bool read = BikeMesh::PutOn(fp.barsShape, a_file, &third);
				REX::INFO("first person: the handlebar's copy wears {} ({}){}{}", a_file, a_how, read ? "" : ": CAN'T READ it, it keeps the one before",
					!read ? "" : third > 0 ? " (the sun's third shadow band had commands, thrown away)" : third < 0 ? " (not a lighting shape: third shadow band left alone)" : "");
				fp.barsWears = a_file;
			}

			// Build 91: a change of the fork's look while the copy hangs (the fork can break while she rides in first person) is put on
			// it with the bike's look, by the game's main thread right after the frame's drawing (PutOnPendingLook), as on the bike
			// since build 90. The job threads are done then, the player's update among them, so nothing else uses the copy.
			void FollowFork()
			{
				auto&       fp = S().fp;
				const char* file = S().parts.worn[BikeLook::kFork];
				if (fp.bars && fp.barsShape && fp.barsOn && file != fp.barsWears) {
					Wear(file, "with the bike's look, by the game's main thread right after the frame's drawing");
				}
			}

			// a_bodyW: her first-person body's root as the game places it after this update; a_from: her position (her first-person
			// body's places are from it)
			void Place(const Rider::Xf& a_bodyW, const Vec3& a_from)
			{
				auto&       s = S();
				auto&       fp = s.fp;
				const auto& p = s.parts;
				const auto  ref = CrateRef();
				const auto  bike3D = ref ? ref->Get3D() : nullptr;
				const auto  body = fp.body ? fp.body->IsNode() : nullptr;
				fp.barsWrote = false;
				const char* off = !Cfg().fpBars                          ? "off in the ini" :
				                  !Cfg().fpArms || !fp.armsOk            ? "her arms aren't on the grips" :
				                  !p.found || !bike3D || p.root != bike3D ? "the bike's handlebar isn't there" :
				                  !body                                   ? "no first-person body" :
				                                                            nullptr;
				if (off) {
					TakeOff(off);
					return;
				}
				if (fp.barsOn && fp.barsOn.get() != fp.body) {
					TakeOff("her first-person body changed");
				}
				if (fp.bars && fp.barsFor != p.root) {
					TakeOff("the bike's 3D changed");  // build 91: a new copy, which takes the new 3D's look as it is made
				}
				bool made = false;
				if (!fp.bars) {
					if (fp.barsFailed) {
						return;
					}
					const double start = Platform::NowSeconds();
					auto            bars = Load();
					RE::BSGeometry* shape = nullptr;
					int             kids = 0;
					for (decltype(bars->children.capacity()) i = 0; bars && i < bars->children.capacity(); ++i) {
						if (const auto& kid = bars->children[i]) {
							++kids;
							shape = kid->IsGeometry() ? kid->IsGeometry() : shape;
						}
					}
					shape = kids == 1 ? shape : nullptr;
					if (!shape) {
						fp.barsFailed = true;
						REX::WARN("first person: the handlebar's copy: Meshes\\{} {}: her hands stay drawn over the grips (as build 80d)", kModel,
							bars ? "isn't as made (a node with one shape, MC_Handlebar1stShape, on it)" : "can't be read");
						return;
					}
					fp.bars = bars;
					fp.barsShape = shape;
					fp.barsWears = BikeLook::kOldFile;  // as made
					fp.barsFor = p.root;
					fp.barsHaveLast = false;
					body->AttachChild(fp.bars.get(), false);  // after what hangs on it already
					fp.barsOn.reset(fp.body);
					REX::INFO("first person: the handlebar's copy (\"{}\" with \"{}\") made from Meshes\\{} and hung on her first-person body \"{}\" ({:.1f} ms)",
						bars->name.c_str(), shape->name.c_str(), kModel, fp.body->name.c_str(), (Platform::NowSeconds() - start) * 1000.0);
					made = true;
				}
				// the fork's material file, the one on the bike: here as the copy is made (it hasn't been drawn yet); a change while it
				// hangs goes on with the bike's look, after the frame's drawing (build 91, FollowFork); here only if that moment isn't hooked
				// (build 167: nor as long as the bike's model has not been given its look: that comes after this frame's drawing, and the copy's with it)
				if (const char* file = p.worn[BikeLook::kFork]; file != BikeLook::kNotKnown && file != fp.barsWears && (made || !g_lookAfterDrawing)) {
					Wear(file, made ? "as it is made, before it is drawn" : "in the player's update: the moment after the drawing isn't hooked");
				}
				// where the bike's fork is, from her position; its local from her body's root as the game places it
				Rider::Xf w = ToXf(p.fork->world);
				w.t = w.t - a_from;
				const float ps = a_bodyW.s != 0.0f ? a_bodyW.s : 1.0f;
				Rider::Xf   l;
				l.R = a_bodyW.R.Transposed() * w.R;
				l.t = a_bodyW.R.Transposed() * (w.t - a_bodyW.t) * (1.0f / ps);
				l.s = w.s / ps;
				auto& n = *fp.bars;
				n.local = FromXf(l, n.local);
				n.world = FromXf(w, n.world);
				// where it was drawn in the frame before, as the game's own update keeps it (2270113), for what moved since
				n.previousWorld = fp.barsHaveLast ? fp.barsLast : n.world;
				// its shape from it with the game's own update of a shape's place (2270409: tells its drawing it moved), and the bounds
				fp.barsShape->UpdateWorldData(nullptr);
				fp.barsShape->previousWorld = n.previousWorld;  // its local is none (make_handlebar1st.py)
				fp.barsShape->UpdateWorldBound();
				n.UpdateWorldBound();
				fp.barsLast = n.world;
				fp.barsHaveLast = true;
				fp.barsFrom = { a_from.x, a_from.y, a_from.z };
				fp.barsWrote = true;
				++fp.barsPlaced;
			}

			// at the next frame's start, before the bike moves (reads only): drawn where the bike's fork was? Inside her body's bound?
			void Drawn()
			{
				auto&       fp = S().fp;
				const auto& p = S().parts;
				if (!std::exchange(fp.barsWrote, false) || !fp.bars || !fp.barsOn || !p.fork) {
					return;
				}
				const auto& c = fp.bars->world;
				const RE::NiPoint3 at{ c.translate.x + fp.barsFrom.x, c.translate.y + fp.barsFrom.y, c.translate.z + fp.barsFrom.z };
				fp.barsGap = std::max(fp.barsGap, at.GetDistance(p.fork->world.translate));
				fp.barsTurnGap = std::max(fp.barsTurnGap, TurnAngleDeg(FromNi(c.rotate).Transposed() * FromNi(p.fork->world.rotate)));
				const auto& bb = fp.barsOn->worldBound;
				const auto& cb = fp.bars->worldBound;
				fp.bodyRadius = fp.barsDrawn == 0 ? bb.fRadius : std::min(fp.bodyRadius, bb.fRadius);
				fp.barsOutside += bb.center.GetDistance(cb.center) + cb.fRadius > bb.fRadius ? 1 : 0;
				++fp.barsDrawn;
			}
		}

		// the two values of her first-person body that are changed while she rides seen through her eyes, as they were
		void PutFirstPersonBodyBack()
		{
			auto&      fp = S().fp;
			const auto player = Player();
			if (fp.saved && player && player->Get3D(true) == fp.body && fp.rootBone && fp.camBone) {
				fp.rootBone->local.translate = fp.rootT0;
				fp.camBone->local.rotate = fp.camR0;
			}
			Handlebar1st::TakeOff("the view left her eyes, or her first-person body changed");  // build 80e
			PutFirstPersonArmsBack(player && fp.body && player->Get3D(true) == fp.body);  // build 80
			fp.saved = fp.wrote = false;
			fp.nicam = fp.body = fp.rootBone = fp.camBone = nullptr;  // looked up again next time
		}

		// Her first-person body's nodes the view is made from. False if they aren't as in the game's skeleton (logged once a
		// body): the view is then left to the game.
		bool FindFirstPersonNodes()
		{
			auto&      fp = S().fp;
			const auto state = FirstPersonState();
			const auto nicam = state ? *reinterpret_cast<RE::NiAVObject**>(reinterpret_cast<std::byte*>(state) + 0x50) : nullptr;
			const auto body = Player()->Get3D(true);
			if (nicam == fp.nicam && body == fp.body) {
				return nicam && !fp.bad;
			}
			// the game picked another camera node, or this is another first-person body (or the first look at it): what was
			// changed on this body is put back (another body's isn't touched, it may be gone)
			PutFirstPersonBodyBack();
			fp.nicam = nicam;
			fp.body = body;
			fp.camBone = fp.rootBone = nullptr;
			fp.saved = fp.wrote = false;
			fp.bad = true;
			static const RE::BSFixedString kCamera("Camera");
			static const RE::BSFixedString kRoot("Root");
			RE::NiAVObject* cam = nicam;
			for (int k = 0; k < 3 && cam && !(cam->name == kCamera); ++k) {
				cam = cam->parent;
			}
			// build 195: other mods hang nodes of their own between the two ("Uneducated Shooter": CameraInserted1st, for leaning); up to 194
			// that left the view to the game, standing on the bike. What lies between is one step, as in her body (build 182)
			RE::NiAVObject* root = cam && cam->name == kCamera ? cam->parent : nullptr;
			std::string     between;
			for (int k = 0; k < ExtraBones::kMost && root && root != body && root->parent && !(root->name == kRoot); ++k, root = root->parent) {
				between += std::format("{}\"{}\"", between.empty() ? "" : ", ", root->name.c_str());
			}
			int  depth = 0;
			bool under = false;
			for (const RE::NiAVObject* p = root ? root->parent : nullptr; p && depth < 4 && !under; p = p->parent, ++depth) {
				under = p == body;
			}
			const char* why = !nicam ? "the game has no camera node for it" : !cam || !(cam->name == kCamera) ? "no \"Camera\" bone above the camera node" :
			                  !root || !(root->name == kRoot)                ? "the \"Camera\" bone isn't on \"Root\"" :
			                  !body || !under                                ? "its \"Root\" bone isn't in it" :
			                                                                   nullptr;
			if (why) {
				REX::WARN("first person: her first-person body isn't as expected ({}{}): the view stays the game's own", why, between.empty() ? "" : "; above it: " + between);
				return false;
			}
			fp.camBone = cam;
			fp.rootBone = root;
			fp.rootT0 = root->local.translate;
			fp.camR0 = cam->local.rotate;
			fp.saved = true;
			fp.bad = false;
			// reads only: how the game's own camera node is turned against the body (the view is made level along her heading
			// from the same frame, so about 0 is expected), and where it is
			const Mat3  rel = ToXf(body->world).R.Transposed() * ToXf(nicam->world).R;
			const auto& n = nicam->world.translate;
			REX::INFO("first person: her first-person body found: the view's node \"{}\" is {} below the \"Camera\" bone, \"Root\" {} below the body's root{}; the game's own view node is turned {:.1f} deg from the body and stands at ({:.1f}, {:.1f}, {:.1f}) from her position",
				nicam->name.c_str(), nicam == cam ? "the bone itself, 0" : nicam->parent == cam ? "1 node" : "2 nodes", depth == 1 ? "right" : std::format("{} nodes", depth),
				body->parent ? " (it has a parent)" : "", TurnAngleDeg(rel), n.x, n.y, n.z);
			if (!between.empty()) {
				REX::INFO("first person: a skeleton of another mod's, with nodes of its own between \"Camera\" and \"Root\": {}", between);
			}
			return true;
		}

		void EnterFirstPersonRide()
		{
			auto&      fp = S().fp;
			const auto player = Player();
			const float before = player->data.angle.x;
			fp.on = true;
			fp.haveLastView = false;
			fp.pipNoted = false;     // build 244
			fp.pausedEyeOk = false;  // build 107: until the first placement
			player->data.angle.x = 0.0f;  // her body level; looking up and down is the view's own while she rides
			const auto& cfg = Cfg();
			const float start = std::clamp(cfg.fpStartDownDeg, -cfg.fpLookUpDeg, cfg.fpLookDownDeg);
			const auto  turn = OnFootTurnSpeed();  // build 79c
			fp.turnYaw = turn.yaw;
			fp.turnPitch = turn.pitch;
			if (const auto state = FirstPersonState()) {
				auto* const b = reinterpret_cast<std::byte*>(state);
				*reinterpret_cast<float*>(b + 0x60) = 0.0f;  // straight ahead every time (Arli)
				*reinterpret_cast<float*>(b + 0x64) = start * 0.0174532925f;  // build 79b: and down at the handlebars, so she knows at once she's on the bike (Arli)
			}
			REX::INFO("first person: riding seen through her own eyes{} (her pitch was {:.1f} deg, now 0; looking {} deg down from her head; turning as on foot, {:.0f} deg/s and up and down {:.0f} x{} for each unit of the look controls: {}, RotationSpeedCondition x{:.2f})",
				PipboyView() ? ", for the Pip-Boy (the game's own switch from outside)" : "", before * 57.29578f, start, turn.yaw * 57.29578f, turn.pitch * 57.29578f, *g_pitchSpeedRatio, turn.fromRecord ? "Player_Default_MT" : "pi (Player_Default_MT not read)", turn.cond);
		}

		void LeaveFirstPersonRide()
		{
			auto&      s = S();
			auto&      fp = s.fp;
			const auto cam = Camera();
			const bool outside = s.riding && !Inserting() && cam && cam->QCameraEquals(RE::CameraState::k3rdPerson);
			fp.on = false;
			if (fp.pipboy) {  // build 105: the Pip-Boy put away seen from outside (the game switched the view back)
				REX::INFO("Pip-Boy: away again after {:.1f} s ({} frames, and {} while the game was paused with her eyes kept at her seat), the view back where it was", Platform::NowSeconds() - fp.pipSince,
					fp.pipFrames, fp.pausedPlaced);
				fp.pipboy = false;
			}
			fp.pipLookKept = false;
			fp.pausedEyeOk = false;
			PutFirstPersonBodyBack();
			if (outside && fp.haveThirdPitch) {
				Player()->data.angle.x = fp.thirdPitch;  // the view from outside looks down as far as when she left it
			}
			REX::INFO("first person: {}", !s.riding ? "she got off" : Inserting() ? "a core is going in (its own view)" : outside ? "seen from outside again" : "the view changed");
		}

		// right after the game's update: its first-person view of this update, before the bike moves (reads only)
		void NoteFirstPersonCamera()
		{
			auto& fp = S().fp;
			fp.haveOld = false;
			const auto cam = Camera();
			const auto state = FirstPersonState();
			RE::NiNode* const root = cam ? cam->cameraRoot.get() : nullptr;
			if (!fp.on || !fp.stateRan || !root || !state || cam->currentState.get() != state) {
				return;
			}
			state->GetRotation(fp.qOld);
			fp.rootOld = root->local.rotate;
			fp.haveOld = true;
		}

		// After the frame step: her eyes where her posed head has them now, and the view placed there.
		void PlaceFirstPersonView()
		{
			auto&      s = S();
			auto&      fp = s.fp;
			const auto cam = Camera();
			const auto player = Player();
			const bool ran = std::exchange(fp.stateRan, false);
			const bool haveOld = std::exchange(fp.haveOld, false);
			if (!cam || !player) {
				return;
			}
			if (!s.riding) {
				fp.haveThirdPitch = false;
			} else if (!fp.on && !Inserting() && cam->QCameraEquals(RE::CameraState::k3rdPerson)) {
				fp.thirdPitch = player->data.angle.x;
				fp.haveThirdPitch = true;
			}
			if (const bool want = FirstPersonRiding() && CrateRef(); want != fp.on) {
				want ? EnterFirstPersonRide() : LeaveFirstPersonRide();
			}
			Between camOn;  // build 195: what lies between the Camera bone and Root now (nothing in the game's skeleton)
			if (!fp.on || !ran || !FindFirstPersonNodes() || !FindBetween(fp.camBone, fp.rootBone, camOn)) {
				return;
			}
			// build 105: the Pip-Boy up. What the plugin writes that the game's raise doesn't write itself goes back once: the Camera
			// bone's turn and her arms. Meanwhile her eyes stay at her seat (the whole body moved, so the raise's view of the Pip-Boy
			// is as the game makes it); her arms, the Camera bone's turn and the look are the game's.
			const bool pip = PipboyView();
			if (pip != fp.pipboy) {
				fp.pipboy = pip;
				const double now = Platform::NowSeconds();
				if (pip) {
					const bool same = player->Get3D(true) == fp.body;
					if (fp.saved && same) {
						fp.camBone->local.rotate = fp.camR0;
					}
					PutFirstPersonArmsBack(same);
					fp.pipSince = now;
					fp.pipFrames = 0;
					fp.pausedPlaced = 0;
					const auto b = reinterpret_cast<const std::byte*>(FirstPersonState());
					REX::INFO("Pip-Boy: up while riding: her first-person arms, the view's turn and the look are the game's while it's up, her eyes stay at her seat; her look {}{:+.0f} deg aside, {:+.0f} down (the game's own look now {:+.1f}, {:+.1f})",
						fp.pipLookKept ? "kept for after: " : "(not kept, the game's look hasn't run yet) ", fp.pipAside * 57.29578f, fp.pipDown * 57.29578f,
						b ? *reinterpret_cast<const float*>(b + 0x60) * 57.29578f : 0.0f, b ? *reinterpret_cast<const float*>(b + 0x64) * 57.29578f : 0.0f);
				} else {
					REX::INFO("Pip-Boy: away again after {:.1f} s ({} frames, and {} while the game was paused with her eyes kept at her seat): her arms back on the grips, her look back to {:+.0f} deg aside, {:+.0f} down",
						now - fp.pipSince, fp.pipFrames, fp.pausedPlaced, fp.pipAside * 57.29578f, fp.pipDown * 57.29578f);
				}
			}
			fp.pipFrames += pip ? 1 : 0;
			const auto& pz = s.pose;
			const auto  head = pz.ok ? pz.bones[Rider::kHead] : nullptr;
			const auto  comParent = pz.ok && pz.bones[Rider::kCOM] ? pz.bones[Rider::kCOM]->parent : nullptr;
			const auto  actorRoot = player->Get3D(false);
			const auto  state = FirstPersonState();
			RE::NiNode* const camRoot = cam->cameraRoot.get();
			if (!head || !comParent || !actorRoot || !state || !camRoot || pz.restMode < 0) {
				return;
			}

			// her eyes: where they are on her head standing, carried along with her head as it is posed now
			const auto A = ToXf(actorRoot->world);
			Mat3       rest = A.R.Transposed() * ToXf(comParent->world).R;  // the head standing, in her body's frame
			for (const int i : { Rider::kCOM, Rider::kSpine1, Rider::kSpine2, Rider::kChest, Rider::kNeck, Rider::kHead }) {
				rest = (pz.between[i].count ? rest * StepOf(pz.between[i]).R : rest) * RestTurn(i, pz.restMode);
			}
			const auto h = ToXf(head->world);
			const Vec3 eye = h.t + h.R * (rest.Transposed() * (kEyeRest - kHeadRest) * h.s);
			// the way the bike faces: the view looks along it (her heading follows the bike at HeadingFollow and lags in turns)
			const Vec3 fwd = BodyRotation(s.vehicle.RenderRotation()).Col(1);
			const Mat3 bikeTurn = Quat::AxisAngle({ 0, 0, 1 }, -std::atan2(fwd.x, fwd.y)).ToMat3();
			// her head's turn from standing, in the bike's frame: round (left out), up, and to the side
			const Mat3  D = bikeTurn.Transposed() * h.R * rest.Transposed();
			const float up = std::asin(std::clamp(D.m[2][1], -1.0f, 1.0f));
			const float roll = std::atan2(-D.m[2][0], D.m[2][2]);
			fp.headTurn = std::atan2(-D.m[0][1], D.m[1][1]) * 57.29578f;
			fp.headDown = -up * 57.29578f;
			fp.headRoll = roll * 57.29578f;
			const Mat3 view = bikeTurn * Quat::AxisAngle({ 1, 0, 0 }, up).ToMat3() * Quat::AxisAngle({ 0, 1, 0 }, roll).ToMat3();

			// her first-person body's root as the game places it after this update (D7C430): turned to her heading, her pitch
			// being 0, at its place (it moves a few hundredths of a unit as she turns)
			Rider::Xf bodyL = ToXf(fp.body->local);
			bodyL.R = Quat::AxisAngle({ 0, 0, 1 }, -player->data.angle.z).ToMat3();
			Rider::Xf parentW = fp.body->parent ? Then(ToXf(fp.body->parent->world), bodyL) : bodyL;
			const Rider::Xf bodyW = parentW;  // build 80e: the body's root itself
			std::array<RE::NiAVObject*, 4> above{};  // nodes between the body's root and the Root bone (none in the game's skeleton)
			int                            na = 0;
			for (auto p = fp.rootBone->parent; p && p != fp.body && na < 4; p = p->parent) {
				above[na++] = p;
			}
			for (int k = na - 1; k >= 0; --k) {
				parentW = Then(parentW, ToXf(above[k]->local));
			}
			std::array<RE::NiAVObject*, 4> below{};  // from the camera node up to the Camera bone's child
			int                            nb = 0;
			for (auto p = fp.nicam; p && p != fp.camBone && nb < 4; p = p->parent) {
				below[nb++] = p;
			}
			Rider::Xf under{};
			for (int k = nb - 1; k >= 0; --k) {
				under = Then(under, ToXf(below[k]->local));
			}

			// the Camera bone turned so the view's node is turned as wanted, and the Root bone moved so that node is at her eyes
			// (the first-person body's places are taken from her position)
			Rider::Xf       rootL = ToXf(fp.rootBone->local);
			Rider::Xf       camL = ToXf(fp.camBone->local);
			const Rider::Xf rootW = Then(parentW, rootL);  // its turn doesn't change
			const Rider::Xf camStep = StepOf(camOn);        // build 195
			if (!pip) {
				camL.R = Rider::Orthonormalized((rootW.R * camStep.R).Transposed() * view * under.R.Transposed());
			}
			const Vec3 eyeHere = eye - FromNi(player->data.location);
			fp.pausedEye = eyeHere;  // build 107
			fp.pausedEyeOk = true;
			const Vec3 v = Then(Then(camStep, camL), under).t;  // the view's node as seen from Root
			rootL.t = parentW.R.Transposed() * (eyeHere - parentW.t - rootW.R * (v * rootW.s)) * (1.0f / parentW.s);
			fp.rootBone->local = FromXf(rootL, fp.rootBone->local);
			if (!pip) {
				fp.camBone->local = FromXf(camL, fp.camBone->local);
			}
			// their places in the world at once, for the game's getters below (its refresh after this update makes the same)
			const bool      row = Cfg().renderTranspose;
			RE::NiTransform w = FromXf(parentW, fp.rootBone->world);
			const auto put = [&](RE::NiAVObject* a_node) {
				w = ComposeWorld(w, a_node->local, row);
				a_node->world = w;
			};
			put(fp.rootBone);
			for (int k = camOn.count - 1; k >= 0; --k) {
				put(camOn.node[k]);
			}
			put(fp.camBone);
			for (int k = nb - 1; k >= 0; --k) {
				w = ComposeWorld(w, below[k]->local, row);
				below[k]->world = w;
			}
			if (!pip) {
				PoseFirstPersonArms(Then(parentW, rootL), FromNi(player->data.location));  // build 80: her arms on the grips, seen from there
			}
			Handlebar1st::Place(bodyW, FromNi(player->data.location));                 // build 80e: and the handlebar drawn with them

			// the view, as the game's own update makes it (its turn and place from the two getters, at her position), but now
			// that the bike has moved. The camera's own shake, in the turn the game gave the camera root, is kept.
			RE::NiQuaternion q;
			state->GetRotation(q);
			RE::NiPoint3 t;
			state->GetTranslation(t);
			const RE::NiPoint3 at{ player->data.location.x + t.x, player->data.location.y + t.y, player->data.location.z + t.z };
			Mat3 turn = StoredTurn(q);
			if (haveOld) {
				turn = FromNi(fp.rootOld) * StoredTurn(fp.qOld).Transposed() * turn;
			}
			fp.gameSpot = camRoot->local.translate.GetDistance(at);
			fp.maxGameSpot = std::max(fp.maxGameSpot, fp.gameSpot);
			camRoot->local.rotate = ToNi(turn);
			camRoot->local.translate = at;
			RE::NiUpdateData ud{};
			camRoot->Update(ud);
			++fp.placed;
			if (fp.haveLastView) {
				fp.step = fp.lastView.GetDistance(at);
				fp.maxStep = std::max(fp.maxStep, fp.step);
			}
			fp.lastView = at;
			fp.haveLastView = true;
			// for the check at the next frame's start (reads only)
			fp.viewGap = std::max(fp.viewGap, (FromNi(fp.nicam->world.translate) - eyeHere).Length());
			fp.wrote = true;
			fp.wroteRootT = fp.rootBone->local.translate;
			fp.wroteCamR = fp.camBone->local.rotate;
			fp.wroteNicamT = fp.nicam->world.translate;
			fp.wroteView = at;
			fp.wroteBodyR = FromXf(bodyL, fp.body->local).rotate;
		}

		// Build 107: while the game is paused for the Pip-Boy (most of its raise and the whole time its screen is up), the game's main
		// thread runs PipboyManager's update (B510B0, ID 2225467) each frame: her animation update (player vfunc 0x9F), her first-person
		// body's places (1416C8570 on its root), then the camera (PlayerCamera vfunc 0x18). The plugin's placement runs after the
		// player's update, which doesn't run then, so her animation update put her first-person body back where it is for someone
		// standing and the view stood 0.94 m above her eyes (build 106 Test 1). Called right after her animation update there: the
		// Root bone is put as PlaceFirstPersonView puts it, so the view's node is at her eyes as last placed (nothing moves while the
		// game is paused) with the Camera bone as the animation has it. The game's own update of her first-person body then takes it
		// to her arms and the Pip-Boy, and the camera reads the view's node from there. Her arms and the view's turn stay the game's.
		void PlaceRootWhilePaused()
		{
			auto&      fp = S().fp;
			const auto player = Player();
			Between    camOn;  // build 195
			if (!fp.pausedEyeOk || !fp.rootBone || !fp.camBone || !fp.nicam || !fp.body || !player || player->Get3D(true) != fp.body || !FindBetween(fp.camBone, fp.rootBone, camOn)) {
				return;
			}
			Rider::Xf parentW = fp.body->parent ? Then(ToXf(fp.body->parent->world), ToXf(fp.body->local)) : ToXf(fp.body->local);
			std::array<RE::NiAVObject*, 4> above{};  // nodes between the body's root and the Root bone (none in the game's skeleton)
			int                            na = 0;
			for (auto p = fp.rootBone->parent; p && p != fp.body && na < 4; p = p->parent) {
				above[na++] = p;
			}
			for (int k = na - 1; k >= 0; --k) {
				parentW = Then(parentW, ToXf(above[k]->local));
			}
			std::array<RE::NiAVObject*, 4> below{};  // from the view's node up to the Camera bone's child
			int                            nb = 0;
			for (auto p = fp.nicam; p && p != fp.camBone && nb < 4; p = p->parent) {
				below[nb++] = p;
			}
			Rider::Xf under{};
			for (int k = nb - 1; k >= 0; --k) {
				under = Then(under, ToXf(below[k]->local));
			}
			Rider::Xf       rootL = ToXf(fp.rootBone->local);
			const Rider::Xf camL = ToXf(fp.camBone->local);
			const Rider::Xf rootW = Then(parentW, rootL);
			const Vec3      v = Then(Then(StepOf(camOn), camL), under).t;  // build 195: with what lies between
			rootL.t = parentW.R.Transposed() * (fp.pausedEye - parentW.t - rootW.R * (v * rootW.s)) * (1.0f / parentW.s);
			fp.rootBone->local = FromXf(rootL, fp.rootBone->local);
			++fp.pausedPlaced;
		}

		// At the start of the next frame's animation update: was it drawn as placed? (reads only)
		void FirstPersonDrawn()
		{
			auto&      fp = S().fp;
			const auto player = Player();
			const bool arms = std::exchange(fp.armsWrote, false);
			if (!std::exchange(fp.wrote, false) || !fp.on || !player || player->Get3D(true) != fp.body || !fp.rootBone) {
				fp.barsWrote = false;
				return;
			}
			Handlebar1st::Drawn();  // build 80e
			// build 80: her first-person arms: changed after they were put? Her hands drawn where they were put?
			if (arms && FpArmsCurrent()) {
				bool changed = false;
				for (const auto& b : fp.arm) {
					const auto local = b.saved ? FpLocal(b) : nullptr;
					changed = changed || (local && !SameTransform(*local, b.wrote));
				}
				fp.armRewritten += changed ? 1 : 0;
				for (int side = 0; side < 2; ++side) {
					if (const auto hw = FpWorld(fp.arm[side == 0 ? Rider::kLHand : Rider::kRHand])) {
						fp.handGap = std::max(fp.handGap, hw->translate.GetDistance(fp.wroteHand[side]));
					}
				}
			}
			const auto same = [](const RE::NiMatrix3& a, const RE::NiMatrix3& b) { return std::memcmp(&a, &b, sizeof(a)) == 0; };
			const auto& rt = fp.rootBone->local.translate;
			if (rt.x != fp.wroteRootT.x || rt.y != fp.wroteRootT.y || rt.z != fp.wroteRootT.z) {
				++fp.rootRewritten;
			}
			if (!same(fp.camBone->local.rotate, fp.wroteCamR)) {
				++fp.camRewritten;
			}
			fp.drawnGap = std::max(fp.drawnGap, fp.nicam->world.translate.GetDistance(fp.wroteNicamT));
			fp.bodyTurnGap = std::max(fp.bodyTurnGap, TurnAngleDeg(FromNi(fp.body->local.rotate).Transposed() * FromNi(fp.wroteBodyR)));
			if (const auto cam = Camera(); cam && cam->cameraRoot) {
				fp.drawnView = std::max(fp.drawnView, cam->cameraRoot->world.translate.GetDistance(fp.wroteView));
			}
		}

		// once a second while she rides seen through her eyes (from LogCamera)
		void LogFirstPerson()
		{
			auto&      fp = S().fp;
			const auto state = FirstPersonState();
			const auto b = state ? reinterpret_cast<const std::byte*>(state) : nullptr;
			REX::INFO("first person: view placed at her eyes {} times (look updates {}, turn gate {}, pitch lock {}{}); her head {:+.1f} deg down, {:+.1f} to the side, turned {:+.1f} (left out); looking {:+.0f} deg aside, {:+.0f} down (this second she looked {:.0f} aside and {:.0f} up and down, the stick held all the way for up to {:.1f} s); her pitch {:.1f}; the game's own place for the view was up to {:.1f} units off, the view moved up to {:.2f} a frame",
				fp.placed, fp.looks, fp.yawGates, fp.pitchLocks, fp.offThread ? std::format(", {} off the main thread", fp.offThread) : std::string{}, fp.headDown, fp.headRoll, fp.headTurn,
				b ? *reinterpret_cast<const float*>(b + 0x60) * 57.29578f : 0.0f, b ? *reinterpret_cast<const float*>(b + 0x64) * 57.29578f : 0.0f,
				fp.lookTurned * 57.29578f, fp.lookTilted * 57.29578f, fp.lookHeld, Player()->data.angle.x * 57.29578f,
				fp.maxGameSpot, fp.maxStep);
			REX::INFO("first person: DRAWN against placed: the view's node {:.2f} units (ours {:.3f}), the camera {:.2f}, her body's root turned {:.2f} deg off; changed before drawing: Root {} times, Camera {}",
				fp.drawnGap, fp.viewGap, fp.drawnView, fp.bodyTurnGap, fp.rootRewritten, fp.camRewritten);
			if (Cfg().fpArms) {  // build 80
				REX::INFO("first person: her arms put where her body's are {} times ({} bones{}), then the places of {} of her first-person bones worked out from the Root bone ({} things hung on them); the game's animation had set up to {} of them since the time before; DRAWN hands up to {:.2f} units from where put, arms changed before drawing {} times{}",
					fp.armsPosed, fp.armCount, fp.armsFor && !fp.armsOk ? ", NOT as expected: the game's own" : "", fp.placesDone, fp.placesHung, fp.armsByGame, fp.handGap, fp.armRewritten,
					fp.pipShown ? std::format("; her Pip-Boy switched on {} times", fp.pipShown) : std::string{});
			}
			if (Cfg().fpBars && (fp.bars || fp.barsPlaced)) {  // build 80e
				REX::INFO("first person: the handlebar's copy placed {} times, wearing {}; DRAWN against the bike's fork up to {:.2f} units and {:.2f} deg; its bound outside her first-person body's (radius {:.1f}) in {} of {} frames",
					fp.barsPlaced, fp.barsWears ? fp.barsWears : "-", fp.barsGap, fp.barsTurnGap, fp.bodyRadius, fp.barsOutside, fp.barsDrawn);
			}
			fp.barsPlaced = fp.barsDrawn = fp.barsOutside = 0;
			fp.barsGap = fp.barsTurnGap = fp.bodyRadius = 0.0f;
			fp.armsPosed = fp.armRewritten = fp.pipShown = 0;
			fp.armsByGame = 0;
			fp.handGap = 0.0f;
			fp.placed = fp.looks = fp.yawGates = fp.pitchLocks = fp.offThread = fp.rootRewritten = fp.camRewritten = 0;
			fp.maxGameSpot = fp.maxStep = fp.drawnGap = fp.viewGap = fp.drawnView = fp.bodyTurnGap = 0.0f;
			fp.lookTurned = fp.lookTilted = fp.lookHeld = 0.0f;
		}

		// Build 108: the crosshair is switched off for the ride with the game's own switch for it, as the crosshair setting does.
		// The HUD's crosshair (HUDCrosshair, one of HUDMenu's pieces) shows only while its "shown" flag (+0xF1) is set; the game
		// sets that from the player's crosshair setting (bCrosshairEnabled) with HUDComponentBase's 9BC770 (ID 2220247), as the
		// piece is made and when the setting changes (HUDCrosshair's update, 9BD280, compares the setting with its copy at +0x62C).
		// With it off the game fades the piece out itself, and keeps it out through the Pip-Boy's HUD mode and the rest. Up to
		// build 107 the clip's visible was set false once, which the game set back as it faded the piece in again (it ties a
		// clip's visible to its alpha, SetExtDisplayInfoAlpha), after every Pip-Boy (TEST.md build 107 Test 1).
		RE::HUDComponentBase* HudCrosshair()  // the UI's turn (a UI task)
		{
			const auto ui = RE::UI::GetSingleton();
			const auto menu = ui ? ui->GetMenu(RE::BSFixedString("HUDMenu")) : nullptr;
			const auto hud = menu ? static_cast<RE::HUDMenu*>(menu.get()) : nullptr;
			if (!hud) {
				return nullptr;
			}
			const auto vtbl = RE::VTABLE::HUDCrosshair[0].address();
			for (const auto& piece : hud->hudObjects) {
				if (piece && *reinterpret_cast<const std::uintptr_t*>(piece.get()) == vtbl) {
					return piece.get();
				}
			}
			return nullptr;
		}

		void SwitchCrosshair(bool a_on)  // the UI's turn (a UI task)
		{
			const auto crosshair = HudCrosshair();
			if (!crosshair) {
				REX::WARN("crosshair: not found among the HUD's pieces, not {}", a_on ? "switched back" : "switched off");
				return;
			}
			const bool setting = *(reinterpret_cast<const std::uint8_t*>(crosshair) + 0x62C) != 0;  // the crosshair setting, as the piece last read it
			static REL::Relocation<void (*)(RE::HUDComponentBase*, bool)> setShown{ REL::ID(2220247) };
			setShown(crosshair, a_on && setting);
			REX::INFO("crosshair: {} (the game's switch for it, as the crosshair setting does; the setting is {})", a_on ? "back to the crosshair setting" : "off for the ride",
				setting ? "on" : "off");
		}

		// while riding: keep the aiming dot hidden. Up to build 78 she was also kept in third person; since build 79 she can ride
		// seen through her own eyes, unless the three calls that needs couldn't be taken over (InstallFirstPersonHooks)
		// Build 96: the dot is hidden once when the ride starts and shown once when it ends (up to build 95, again twice a second).
		// Since build 108 with the game's own switch for it (SwitchCrosshair): build 96's reading that nothing in the game sets the
		// clip's visible back missed that the game sets it from the clip's alpha. Build 107's watch of the clip (log only) went in
		// build 114, after build 110 Test 1 answered its last question (the crosshair fades out at getting on, before any Pip-Boy).
		void KeepRideView()
		{
			auto&       s = S();
			const auto& cfg = Cfg();
			const auto  cam = Camera();
			if (s.riding && cam && !FirstPersonHooksIn() && !Inserting() && cam->QCameraEquals(RE::CameraState::kFirstPerson)) {
				if (auto third = cam->GetState(RE::CameraState::k3rdPerson)) {
					cam->SetState(third.get());
					++s.cam.firstPersonBlocks;
				}
			}
			const bool hide = s.riding && cfg.hideCrosshair;
			if (hide == s.crosshairHidden) {
				return;  // nothing to change
			}
			s.crosshairHidden = hide;
			if (const auto task = F4SE::GetTaskInterface()) {
				task->AddUITask([hide]() { SwitchCrosshair(!hide); });  // build 108: the game's own switch
			}
		}

		// Build 154: the first-time tips (Tips.h): what is going on right now, for them to choose by
		void UpdateTips(double a_now)
		{
			auto& s = S();
			if (!s.riding || Inserting() || GettingOnOrOff()) {
				s.handsFreeSince = -1.0;
			} else if (s.handsFreeSince < 0.0) {
				s.handsFreeSince = a_now;
			}
			const auto   ui = RE::UI::GetSingleton();
			const auto   calendar = RE::Calendar::GetSingleton();
			const float  hour = calendar && calendar->gameHour ? calendar->gameHour->GetValue() : 12.0f;
			if (Holotape::GetsOffOnPress()) {
				Tips::teller.Known(Tips::kGetOff);  // build 180: the tip says to hold the button; whoever has set this knows
			}
			Tips::Moment m;
			m.riding = s.handsFreeSince >= 0.0 ? a_now - s.handsFreeSince : -1.0;
			m.list = ModifyMenu::LookedAt() >= 0;
			m.dark = s.riding && (hour >= 20.0f || hour < 5.0f) && EngineRunning() && !IsIndoors();
			m.water = s.engineWater.engine.water > 0.0f && Holotape::Damage();
			m.busy = !ui || ui->menuMode != 0 || MenuBlocksKeys() || ConversationOpen() || Player()->IsInCombat();
			Tips::Update(m);
		}

		// --- the CORE meter (build 37) ---
		// A smaller HP meter between the compass and the AP meter: "CORE", the charge bar, and above its right end how
		// many cores she still carries. It is drawn into the game's own HUD movie with the movie's own drawing and text
		// classes, as a child of the compass, so it hides and fades together with the compass, and it is taken out
		// again on getting off. No pointer into the movie is kept: every change looks the piece up by name, so a HUD the
		// game has made anew simply gets a new one. Runs as a UI task (the HUD's own turn).
		// Build 39: that alone was never to be seen. The game paints its HUD movie into a picture of its own and copies
		// only some rectangles of it to the screen: those of the pieces it knows and is showing (HUDMenu::
		// AppendShaderFXInfos collects them, ImageSpaceEffectHUDGlass draws them). So the meter's rectangle is added to
		// that list, when the HUD asks for it (HUDAreasHook).
		namespace CoreMeterUI
		{
			using Scaleform::GFx::Movie;
			using Scaleform::GFx::Value;

			constexpr const char* kName = "MC_CoreMeter";
			constexpr double      kLeft = 233.0, kTop = -8.0, kWidth = 72.0, kHeight = 7.0, kLine = 1.6;  // bracket; compass middle and base = 0, 0
			constexpr double      kLabelSize = 18.0, kCountSize = 16.0;                                   // the HP and AP labels are 25
			constexpr double      kAscent = 0.95, kCapHeight = 0.711, kGutter = 2.0;                      // of the HUD's font, and Flash's text margin

			struct View
			{
				double        percent{ 0.0 };
				std::uint32_t spare{ 0 };
				double        alpha{ 1.0 };
				bool          values{ true };  // false: only the blink moved on
			};

			// the meter's place on the screen (0..1) and its colour, for the HUD's list: only numbers, nothing of the movie
			struct Area
			{
				std::mutex       lock;
				bool             on{ false };
				bool             logged{ false };
				RE::NiRect<float> rect{};
				RE::NiColorA     colour{};
			};

			Area& MeterArea()
			{
				static Area area;
				return area;
			}

			Area& IconArea()  // build 155
			{
				static Area area;
				return area;
			}

			bool FindCompass(Movie& a_movie, Value& a_out)
			{
				return a_movie.GetVariable(&a_out, "root.BottomCenterGroup_mc.CompassWidget_mc") && a_out.IsDisplayObject();
			}

			bool Child(Value& a_parent, const char* a_name, Value& a_out)
			{
				const std::array<Value, 1> name{ Value(a_name) };
				return a_parent.Invoke("getChildByName", &a_out, name) && a_out.IsObject();
			}

			bool Add(Value& a_parent, const Value& a_child)
			{
				const std::array<Value, 1> child{ a_child };
				return a_parent.Invoke("addChild", child);
			}

			// white rectangles (x, y, width, height)
			bool AddShape(Movie& a_movie, Value& a_parent, const char* a_name, double a_x, double a_y, std::initializer_list<std::array<double, 4>> a_rects)
			{
				Value shape, graphics;
				a_movie.CreateObject(&shape, "flash.display.Shape");
				if (!shape.IsObject() || !shape.GetMember("graphics", &graphics) || !graphics.IsObject()) {
					return false;
				}
				const std::array<Value, 2> fill{ Value(std::uint32_t{ 0xFFFFFF }), Value(1.0) };
				bool ok = graphics.Invoke("beginFill", fill);
				for (const auto& r : a_rects) {
					const std::array<Value, 4> rect{ Value(r[0]), Value(r[1]), Value(r[2]), Value(r[3]) };
					ok = graphics.Invoke("drawRect", rect) && ok;
				}
				graphics.Invoke("endFill");
				shape.SetMember("name", Value(a_name));
				shape.SetMember("x", Value(a_x));
				shape.SetMember("y", Value(a_y));
				return Add(a_parent, shape) && ok;
			}

			// one line in the HP label's font, ending at a_right, its letters standing on a_base
			bool AddText(Movie& a_movie, Value& a_parent, const char* a_name, double a_size, double a_right, double a_base, const char* a_text)
			{
				constexpr double kBox = 60.0;
				Value text, format;
				a_movie.CreateObject(&text, "flash.text.TextField");
				a_movie.CreateObject(&format, "flash.text.TextFormat");
				if (!text.IsObject() || !format.IsObject()) {
					return false;
				}
				format.SetMember("font", Value("$MAIN_Font_Bold"));
				format.SetMember("size", Value(a_size));
				format.SetMember("color", Value(std::uint32_t{ 0xFFFFFF }));
				format.SetMember("bold", Value(true));
				format.SetMember("align", Value("right"));
				text.SetMember("name", Value(a_name));
				text.SetMember("embedFonts", Value(true));
				text.SetMember("selectable", Value(false));
				text.SetMember("mouseEnabled", Value(false));
				text.SetMember("width", Value(kBox));
				text.SetMember("height", Value(a_size * 1.7));
				text.SetMember("x", Value(a_right + kGutter - kBox));
				text.SetMember("y", Value(a_base - kGutter - kAscent * a_size));
				text.SetMember("defaultTextFormat", format);  // before the text: it decides how the text looks
				text.SetMember("text", Value(a_text));
				return Add(a_parent, text);
			}

			bool Make(Movie& a_movie, Value& a_compass, Value& a_meter)
			{
				a_movie.CreateObject(&a_meter, "flash.display.Sprite");
				if (!a_meter.IsObject()) {
					return false;
				}
				a_meter.SetMember("name", Value(kName));
				a_meter.SetMember("mouseEnabled", Value(false));
				a_meter.SetMember("mouseChildren", Value(false));
				const bool bracket = AddShape(a_movie, a_meter, "bracket", kLeft, kTop,
					{ { 0.0, 0.0, kLine, kHeight }, { kWidth - kLine, 0.0, kLine, kHeight }, { kLine, kHeight - kLine, kWidth - 2.0 * kLine, kLine } });
				const bool bar = AddShape(a_movie, a_meter, "bar", kLeft + kLine, kTop, { { 0.0, 0.0, kWidth - 2.0 * kLine, kHeight - kLine } });
				const bool label = AddText(a_movie, a_meter, "label", kLabelSize, kLeft - 7.0, kTop + kCapHeight * kLabelSize, "CORE");
				const bool count = AddText(a_movie, a_meter, "count", kCountSize, kLeft + kWidth, kTop - 4.0, "");
				const bool added = Add(a_compass, a_meter);
				REX::INFO("core meter: drawn into the HUD beside the compass (bracket {}, bar {}, label {}, count {}, added {})", bracket, bar, label, count, added);
				return added;
			}

			double Number(const Value& a_of, const char* a_name, double a_default)
			{
				Value v;
				if (!a_of.GetMember(a_name, &v)) {
					return a_default;
				}
				return v.IsNumber() ? v.GetNumber() : v.IsInt() ? v.GetInt() : v.IsUInt() ? v.GetUInt() : a_default;
			}

			// the HUD's colour is a colour setting on each of its pieces: a copy of the compass bar's
			bool BarColour(Value& a_compass, Value& a_colour)
			{
				Value bar, from;
				return a_compass.GetMember("CompassBar_mc", &bar) && bar.IsObject() && bar.GetMember("transform", &from) && from.IsObject() &&
				       from.GetMember("colorTransform", &a_colour) && a_colour.IsObject();
			}

			// puts a colour setting on a piece. It carries an alpha too: set the piece's own after it
			bool SetColour(Value& a_piece, const Value& a_colour)
			{
				Value to;
				return a_piece.GetMember("transform", &to) && to.IsObject() && to.SetMember("colorTransform", a_colour);
			}

			RE::NiColorA ColourOf(const Value& a_colour)
			{
				return { static_cast<float>(Number(a_colour, "redMultiplier", 1.0)), static_cast<float>(Number(a_colour, "greenMultiplier", 1.0)),
					static_cast<float>(Number(a_colour, "blueMultiplier", 1.0)), 1.0f };
			}

			// the compass bar's colour on a piece of ours. Returns that colour.
			RE::NiColorA CopyColour(Value& a_compass, Value& a_meter)
			{
				Value colour;
				return BarColour(a_compass, colour) && SetColour(a_meter, colour) ? ColourOf(colour) : RE::NiColorA{ 1.0f, 1.0f, 1.0f, 1.0f };
			}

			// build 166: the game's own warning colour (HUDColorTypes 5), the red of the radiation in the health bar. From the game's settings, as the game takes it
			const std::array<double, 3>& WarningColour()
			{
				static const auto colour = []() {
					const auto part = [](const char* a_name, std::int32_t a_default) {
						const auto setting = RE::GetINISetting(a_name);
						return (setting && setting->GetType() == RE::Setting::SETTING_TYPE::kInt ? setting->GetInt() : a_default) / 255.0;
					};
					return std::array<double, 3>{ part("iHUDColorWarningR:Interface", 238), part("iHUDColorWarningG:Interface", 86), part("iHUDColorWarningB:Interface", 55) };
				}();
				return colour;
			}

			// where the meter (or the damage icon) is on the screen, worked out the way the game does it for its own pieces
			void SetArea(Movie& a_movie, Value& a_meter, const RE::NiColorA& a_colour, Area& area)
			{
				Value root, box;
				if (!a_movie.GetVariable(&root, "root") || !root.IsDisplayObject()) {
					return;
				}
				const std::array<Value, 1> in{ root };
				if (!a_meter.Invoke("getBounds", &box, in) || !box.IsObject()) {
					return;
				}
				const double x = Number(box, "x", 0.0), y = Number(box, "y", 0.0), w = Number(box, "width", 0.0), h = Number(box, "height", 0.0);
				const auto   frame = a_movie.GetVisibleFrameRect();
				Scaleform::GFx::Viewport view{};
				a_movie.GetViewport(&view);
				const double frameW = frame.x2 - frame.x1, frameH = frame.y2 - frame.y1;
				if (w <= 0.0 || h <= 0.0 || frameW <= 0.0 || frameH <= 0.0 || view.bufferWidth <= 0 || view.bufferHeight <= 0) {
					return;
				}
				const auto across = [&](double a_x) { return static_cast<float>(((a_x - frame.x1) * view.width / frameW + view.left) / view.bufferWidth); };
				const auto down = [&](double a_y) { return static_cast<float>(((a_y - frame.y1) * view.height / frameH + view.top) / view.bufferHeight); };
				const std::lock_guard guard{ area.lock };
				area.rect = RE::NiRect<float>(across(x), across(x + w), down(y), down(y + h));
				area.colour = a_colour;
				area.on = true;
			}

			// the HUD is collecting the rectangles it will show: add the meter's. Not when there are none (the whole HUD is
			// hidden then, the compass and the meter with it).
			void AddArea(RE::BSTAlignedArray<RE::UIShaderFXInfo>& a_list, Area& area, const char* a_what)
			{
				const std::lock_guard guard{ area.lock };
				if (!area.on || a_list.empty()) {
					return;
				}
				RE::UIShaderFXInfo info{};
				info.renderQuad = area.rect;
				info.shaderFX.colorMultipliers = area.colour;
				info.shaderFX.colorBrightness = 1.0f;
				info.shaderFX.enabledStates.set(RE::UIShaderColors::Flags::kColorMultiplier);
				a_list.push_back(info);
				if (!area.logged) {
					area.logged = true;
					std::string all;
					for (const auto& i : a_list) {
						all += std::format(" [x {:.3f}-{:.3f} y {:.3f}-{:.3f}, {:.2f} {:.2f} {:.2f}]", i.renderQuad.left, i.renderQuad.right, i.renderQuad.top, i.renderQuad.bottom,
							i.shaderFX.colorMultipliers.r, i.shaderFX.colorMultipliers.g, i.shaderFX.colorMultipliers.b);
					}
					REX::INFO("{}: on the list of what the HUD shows; the list (parts of the screen, colour), ours last:{}", a_what, all);
				}
			}

			template <class F>
			void WithHUD(F&& a_do)
			{
				const auto ui = RE::UI::GetSingleton();
				const auto menu = ui ? ui->GetMenu(RE::BSFixedString("HUDMenu")) : nullptr;
				if (const auto movie = menu ? menu->uiMovie.get() : nullptr; movie && movie->asMovieRoot) {
					a_do(*movie);
				}
			}

			void Draw(const View& a_view)
			{
				WithHUD([&](Movie& a_movie) {
					static bool failed = false, missingLogged = false;
					Value       compass, meter;
					if (failed) {
						return;
					}
					if (!FindCompass(a_movie, compass)) {
						if (!missingLogged) {
							missingLogged = true;
							REX::WARN("core meter: the compass isn't where the game's HUD has it (another HUD file?): no meter");
						}
						return;
					}
					bool values = a_view.values;
					if (!Child(compass, kName, meter)) {
						Value made;
						if (!Make(a_movie, compass, made)) {
							failed = true;
							REX::WARN("core meter: couldn't be drawn: no meter this session");
							return;
						}
						meter = made;
						values = true;
					}
					if (values) {
						Value      bar, count;
						const auto number = std::to_string(a_view.spare);
						if (Child(meter, "bar", bar)) {
							bar.SetMember("scaleX", Value(a_view.percent / 100.0));
						}
						if (Child(meter, "count", count)) {
							count.SetMember("text", Value(number.c_str()));
						}
						const auto colour = CopyColour(compass, meter);  // before the blink: it carries an alpha too
						SetArea(a_movie, meter, colour, MeterArea());
					}
					meter.SetMember("alpha", Value(a_view.alpha));
				});
			}

			void Remove()
			{
				{
					auto&                 area = MeterArea();
					const std::lock_guard guard{ area.lock };
					area.on = area.logged = false;
				}
				WithHUD([](Movie& a_movie) {
					Value compass, meter;
					if (FindCompass(a_movie, compass) && Child(compass, kName, meter)) {
						const std::array<Value, 1> child{ meter };
						compass.Invoke("removeChild", child);
						REX::INFO("core meter: taken out of the HUD");
					}
				});
			}

			// --- build 155: the damage icon (BikeIcon.h), drawn, coloured, shown and taken out the same way, on the compass's other side ---
#include "BikeIcon.inc"
			constexpr std::array<std::span<const std::span<const std::int16_t[2]>>, 5> kIconParts{ { kPanels, kEngine, kFrame, kFork, kWheels } };
			constexpr const char* kIconName = "MC_DamageIcon";
			constexpr double      kIconLeft = -294.0, kIconTop = -27.0;  // 92 x 46; midway between the health bar's end and the compass's, in height with both bars

			struct IconView
			{
				std::array<float, 5> inside{};
				std::array<bool, 5>  blinks{};
				std::array<bool, 5>  red{};  // build 166
				float                blink{ 1.0f };

				bool operator==(const IconView&) const = default;
			};

			// one part: its inside solid, or only its outline
			bool AddOutlines(Movie& a_movie, Value& a_parent, const std::string& a_name, std::span<const std::span<const std::int16_t[2]>> a_outlines, bool a_solid)
			{
				Value shape, graphics;
				a_movie.CreateObject(&shape, "flash.display.Shape");
				if (!shape.IsObject() || !shape.GetMember("graphics", &graphics) || !graphics.IsObject()) {
					return false;
				}
				const std::array<Value, 2> fill{ Value(std::uint32_t{ 0xFFFFFF }), Value(1.0) };
				const std::array<Value, 3> line{ Value(0.9), Value(std::uint32_t{ 0xFFFFFF }), Value(1.0) };
				bool                       ok = a_solid ? graphics.Invoke("beginFill", fill) : graphics.Invoke("lineStyle", line);
				for (const auto& outline : a_outlines) {
					for (std::size_t i = 0; i <= outline.size(); ++i) {
						const auto&                p = outline[i % outline.size()];
						const std::array<Value, 2> at{ Value(p[0] * 0.1), Value(p[1] * 0.1) };
						ok = graphics.Invoke(i ? "lineTo" : "moveTo", at) && ok;
					}
				}
				if (a_solid) {
					graphics.Invoke("endFill");
				}
				shape.SetMember("name", Value(a_name.c_str()));
				return Add(a_parent, shape) && ok;
			}

			bool MakeIcon(Movie& a_movie, Value& a_compass, Value& a_icon)
			{
				a_movie.CreateObject(&a_icon, "flash.display.Sprite");
				if (!a_icon.IsObject()) {
					return false;
				}
				a_icon.SetMember("name", Value(kIconName));
				a_icon.SetMember("mouseEnabled", Value(false));
				a_icon.SetMember("mouseChildren", Value(false));
				a_icon.SetMember("x", Value(kIconLeft));
				a_icon.SetMember("y", Value(kIconTop));
				int ok = 0;
				for (std::size_t i = 0; i < kIconParts.size(); ++i) {
					ok += AddOutlines(a_movie, a_icon, std::format("solid{}", i), kIconParts[i], true) ? 1 : 0;
					ok += AddOutlines(a_movie, a_icon, std::format("line{}", i), kIconParts[i], false) ? 1 : 0;
				}
				const bool added = Add(a_compass, a_icon);
				REX::INFO("damage icon: drawn into the HUD between the health bar and the compass ({} of 10 shapes, added {})", ok, added);
				return added;
			}

			// which parts are red now, with the colours as they are in the HUD (read back)
			void LogIconColours(Value& a_icon, const IconView& a_view)
			{
				std::string all;
				for (std::size_t i = 0; i < kIconParts.size(); ++i) {
					Value        line, transform, colour;
					RE::NiColorA c{};
					if (Child(a_icon, std::format("line{}", i).c_str(), line) && line.GetMember("transform", &transform) && transform.IsObject() &&
						transform.GetMember("colorTransform", &colour) && colour.IsObject()) {
						c = ColourOf(colour);
					}
					all += std::format(" [{} {}: {:.2f} {:.2f} {:.2f}]", BikeWear::kNames[BikeIcon::kShown[i]], a_view.red[i] ? "red" : "normal", c.r, c.g, c.b);
				}
				REX::INFO("damage icon: colours{}", all);
			}

			void DrawIcon(const IconView& a_view)
			{
				WithHUD([&](Movie& a_movie) {
					static bool failed = false;
					Value       compass, icon;
					if (failed || !FindCompass(a_movie, compass)) {  // the core meter says so in the log
						return;
					}
					if (!Child(compass, kIconName, icon)) {
						Value made;
						if (!MakeIcon(a_movie, compass, made)) {
							failed = true;
							REX::WARN("damage icon: couldn't be drawn: none this session");
							return;
						}
						icon = made;
					}
					// build 166: each part has a colour of its own, the HUD's or the game's warning red (until then one was on the whole icon). The HUD is shown as
					// it is painted, so one area can hold several (PROGRESS.md, "Red in the HUD").
					Value      hud, red;
					const bool coloured = BarColour(compass, hud) && BarColour(compass, red);
					if (coloured) {
						const auto& warning = WarningColour();
						red.SetMember("redMultiplier", Value(warning[0]));
						red.SetMember("greenMultiplier", Value(warning[1]));
						red.SetMember("blueMultiplier", Value(warning[2]));
					}
					const double alpha = coloured ? Number(hud, "alphaMultiplier", 1.0) : 1.0;
					for (std::size_t i = 0; i < kIconParts.size(); ++i) {
						Value        solid, line;
						const double beat = alpha * (a_view.blinks[i] ? a_view.blink : 1.0);
						if (Child(icon, std::format("solid{}", i).c_str(), solid)) {
							if (coloured) {
								SetColour(solid, a_view.red[i] ? red : hud);
							}
							solid.SetMember("alpha", Value(a_view.inside[i] * beat));
						}
						if (Child(icon, std::format("line{}", i).c_str(), line)) {
							if (coloured) {
								SetColour(line, a_view.red[i] ? red : hud);
							}
							line.SetMember("alpha", Value(beat));
						}
					}
					static std::array<bool, 5> logged{};
					if (a_view.red != logged) {
						logged = a_view.red;
						LogIconColours(icon, a_view);
					}
					SetArea(a_movie, icon, coloured ? ColourOf(hud) : RE::NiColorA{ 1.0f, 1.0f, 1.0f, 1.0f }, IconArea());
				});
			}

			void RemoveIcon()
			{
				{
					auto&                 area = IconArea();
					const std::lock_guard guard{ area.lock };
					area.on = area.logged = false;
				}
				WithHUD([](Movie& a_movie) {
					Value compass, icon;
					if (FindCompass(a_movie, compass) && Child(compass, kIconName, icon)) {
						const std::array<Value, 1> child{ icon };
						compass.Invoke("removeChild", child);
						REX::INFO("damage icon: taken out of the HUD");
					}
				});
			}
		}

		// HUDMenu::AppendShaderFXInfos: the HUD collects the rectangles of its pieces, each time it is drawn
		using HUDAreasFn = void (*)(RE::HUDMenu*, RE::BSTAlignedArray<RE::UIShaderFXInfo>&, RE::BSTAlignedArray<RE::UIShaderFXInfo>&);
		HUDAreasFn g_originalHUDAreas{ nullptr };
		void       HUDAreasHook(RE::HUDMenu* a_this, RE::BSTAlignedArray<RE::UIShaderFXInfo>& a_colour, RE::BSTAlignedArray<RE::UIShaderFXInfo>& a_background)
		{
			g_originalHUDAreas(a_this, a_colour, a_background);
			CoreMeterUI::AddArea(a_colour, CoreMeterUI::MeterArea(), "core meter");
			CoreMeterUI::AddArea(a_colour, CoreMeterUI::IconArea(), "damage icon");
		}

		// Each frame: draws the CORE meter while riding, and again only when something on it has changed.
		void UpdateCoreMeter(double a_now)
		{
			auto&       s = S();
			auto&       m = s.meter;
			const auto& k = s.core;
			const auto  task = F4SE::GetTaskInterface();
			if (!task) {
				return;
			}
			if (!s.riding || !Cfg().coreEnabled || !Holotape::CoreMeter()) {  // build 155: or switched off on the tape
				if (m.shown) {
					m = {};
					task->AddUITask([]() { CoreMeterUI::Remove(); });
				}
				return;
			}
			CoreMeterUI::View v;
			v.spare = m.spare;
			if (m.countedAt < 0.0 || a_now - m.countedAt >= 0.5) {
				m.countedAt = a_now;
				const auto form = RE::TESForm::GetFormByID(Cfg().coreFormID);
				const auto bound = form ? form->As<RE::TESBoundObject>() : nullptr;
				const auto pc = Player();
				v.spare = pc && bound ? pc->GetInventoryObjectCount(bound) : 0;
			}
			const float percent = k.present && !Inserting() ? k.charge : 0.0f;
			v.percent = percent;

			// nearly empty (or nothing left): a slow blink, one every two seconds
			float alpha = 1.0f;
			if (percent < 10.0f && !Inserting()) {
				if (m.blinkSince < 0.0) {
					m.blinkSince = a_now;
				}
				const float u = static_cast<float>(std::fmod(a_now - m.blinkSince, 2.0) / 2.0);
				alpha = u < 0.4f ? 1.0f : u < 0.7f ? 1.0f - 0.8f * (u - 0.4f) / 0.3f : 0.2f + 0.8f * (u - 0.7f) / 0.3f;
			} else {
				m.blinkSince = -1.0;
			}
			v.alpha = alpha;

			v.values = !m.shown || v.spare != m.spare || std::fabs(percent - m.percent) >= 0.25f || (percent <= 0.0f) != (m.percent <= 0.0f);
			if (!v.values && std::fabs(alpha - m.alpha) < 0.01f) {
				return;
			}
			if (v.values) {
				m.percent = percent;
				m.spare = v.spare;
			} else {
				v.percent = m.percent;
			}
			m.shown = true;
			m.alpha = alpha;
			task->AddUITask([v]() { CoreMeterUI::Draw(v); });
		}

		// Build 155: the parts' condition as a picture of the bike (BikeIcon.h), while riding; drawn again only when something on it has changed
		void UpdateDamageIcon(double a_now)
		{
			static CoreMeterUI::IconView shown;
			static bool                  on = false;
			const auto                   task = F4SE::GetTaskInterface();
			if (!task) {
				return;
			}
			if (!S().riding || !Holotape::DamageIcon()) {
				if (on) {
					on = false;
					task->AddUITask([]() { CoreMeterUI::RemoveIcon(); });
				}
				return;
			}
			CoreMeterUI::IconView v;
			bool                  any = false;
			for (std::size_t i = 0; i < v.inside.size(); ++i) {
				const float condition = 100.0f - BikeWear::Of(BikeIcon::kShown[i]);
				v.inside[i] = std::round(BikeIcon::Inside(condition) * 100.0f) / 100.0f;
				any |= v.blinks[i] = BikeIcon::Blinks(condition);
				v.red[i] = BikeIcon::Red(condition);
			}
			v.blink = any ? std::round(BikeIcon::Blink(a_now) * 50.0f) / 50.0f : 1.0f;
			if (on && v == shown) {
				return;
			}
			on = true;
			shown = v;
			task->AddUITask([v]() { CoreMeterUI::DrawIcon(v); });
		}

		void LogCamera(double a_now)
		{
			auto& c = S().cam;
			if (!S().riding || !Cfg().camEnabled || a_now - c.lastLog < 1.0) {
				return;
			}
			c.lastLog = a_now;
			if (S().fp.on) {
				LogFirstPerson();  // build 79: the view from outside isn't in use
				return;
			}
			const auto cam = Camera();
			auto       third = cam ? cam->GetState(RE::CameraState::k3rdPerson) : RE::BSTSmartPointer<RE::TESCameraState>{};
			const auto tps = third ? static_cast<RE::ThirdPersonState*>(third.get()) : nullptr;
			const bool current = cam && tps && cam->currentState.get() == tps;
			REX::INFO("camera: third person {} (state update calls {}, translation reads {}, camera root writes {}), look {:+.0f} deg, distance {:.2f} m{}, zoom {:.2f} (at mount {:.2f}), free rotation {} ({:.2f}, {:.2f}); game's spot {:.2f} m from ours, camera root before our write {:.2f} m from the game's spot{}; DRAWN camera vs ours: {:.2f} m (max {:.2f}); placed after the bike, moving with it up to {:.3f} m a frame",
				current ? "active" : "NOT active", c.updates, c.gets, c.rootWrites, std::asin(std::clamp(c.lastFwdZ, -1.0f, 1.0f)) * 57.29578f,
				c.lastDist, c.hit ? std::format(" (wall check hit {} layer {} at {:.2f} m)", c.hitWhat, c.hitLayer, c.hitDist) : std::string{}, c.lastZoom, c.zoom0, tps ? tps->freeRotationEnabled : false,
				tps ? tps->freeRotation.x : 0.0f, tps ? tps->freeRotation.y : 0.0f, c.gameDiff, (c.rootBefore - c.stateT).Length(),
				c.rootHasParent ? " (root has a parent)" : "", c.rendered, c.maxRendered, c.maxStep);
			if (const auto mode = Holotape::RidingCamera(); mode != RideCamera::Mode::kFree) {  // build 247
				const float heading = BikeForCamera().heading * 57.29578f, view = tps ? tps->freeRotation.x * 57.29578f : 0.0f;
				if (mode == RideCamera::Mode::kFollow) {
					REX::INFO("riding camera: follow, turned by {:+.0f} deg, she looked about in {} frames; the nose at {:.0f}, the view at {:.0f} deg{}", c.turned * 57.29578f, c.lookedFrames, heading, view, c.notCompass ? std::format("; left alone in {} frames, no free look", c.notCompass) : "");
				} else {
					REX::INFO("riding camera: steer, in {} frames, the nose {:+.0f} deg beside the view; the nose at {:.0f}, the view at {:.0f} deg{}", c.steered, c.beside * 57.29578f, heading, view, c.notCompass ? std::format("; left alone in {} frames, no free look", c.notCompass) : "");
				}
			}
			c.turned = 0.0f;
			c.lookedFrames = c.steered = c.notCompass = 0;
			if (c.hiddenFade || c.fadedRoot || c.hiddenCulled || c.into1st) {
				REX::INFO("camera: the game hid the rider: player faded {} frames, her 3D's fade below full {} frames (left to the game); 3D culled {} frames, {} of them two "
						  "updates in a row (left to the game); zooming into first person {} frames, {} of them on a view no longer in use "
						  "(left to the game)",
					c.hiddenFade, c.fadedRoot, c.hiddenCulled, c.culledAgain, c.into1st, c.into1stLeft);
				c.hiddenFade = c.fadedRoot = c.hiddenCulled = c.into1st = c.culledAgain = c.into1stLeft = 0;
			}
			if (c.noFreeRotation) {
				REX::INFO("camera: the game had free camera rotation off in {} frames (her weapon state {}: 0 away, 1-2 coming out, 3 out, "
						  "4-5 going away); left as the game has it",
					c.noFreeRotation, c.noFreeRotationWeapon);
				c.noFreeRotation = 0;
			}
			if (c.firstPersonBlocks) {
				REX::INFO("camera: the game switched to first person {} times; switched back to third person (first person while riding is off: see the first person hooks at the log's start)", c.firstPersonBlocks);
			}
			c.updates = c.gets = c.rootWrites = c.firstPersonBlocks = 0;
			c.maxRendered = c.maxStep = 0.0f;
		}

		// the player's animation update (TESObjectREFR vfunc 0x9F): pose right after it
		using AnimUpdateFn = void (*)(RE::TESObjectREFR*, float);
		AnimUpdateFn g_originalAnimUpdate{ nullptr };
		void         AnimUpdateHook(RE::TESObjectREFR* a_this, float a_delta)
		{
			const bool player = a_this == Player();
			if (player && std::this_thread::get_id() == S().mainThread) {
				MeasureDrawn();  // what the last frame drew, before anything moves again
				FirstPersonDrawn();
				SampleRide();
			}
			if (player) {
				a_delta += std::exchange(S().kneel.skip, 0.0f);  // build 50: once, when she starts working on the bike
				S().kneel.moved += a_delta;                      // build 242
			}
			g_originalAnimUpdate(a_this, a_delta);
			if (player && S().fp.on && PipboyView() && std::this_thread::get_id() != S().mainThread && std::this_thread::get_id() == g_gameMainThread) {
				PlaceRootWhilePaused();  // build 107: the game paused for the Pip-Boy (PipboyManager's update)
			}
			if (player) {
				ApplyRiderPose(0);
			}
		}

		// build 16 ride recorder: one sample per drawn frame, so it holds what was on screen. Reads only. Build 21: taken
		// at the start of the player's next animation update, the first thing her update does. Up to build 20 it was taken
		// at the start of the player's Update, when the pose points had already written the next frame's pose but the bike
		// hadn't moved yet: a state that was never drawn, so it couldn't show the one-frame lag.
		void SampleRide()
		{
			auto&        s = S();
			const auto&  cfg = Cfg();
			const double now = Platform::NowSeconds();
			// build 79b: and for 2 s after she got off, so F11 shows how she lands (Arli once saw her look as if falling)
			const bool gotOff = !s.riding && s.lastDismount >= s.mountedAt && now - s.lastDismount < 2.0;
			if ((!s.riding && !gotOff) || !cfg.recEnabled) {
				return;
			}
			const auto          gs = RE::BSGraphics::State::GetSingleton();
			const std::uint32_t fc = gs ? gs->frameCount : 0u;
			if (gs && fc == s.recLastFrame) {
				return;  // a second player update in the same drawn frame
			}
			Recorder::Sample r;
			r.gotOff = gotOff;
			r.frame = fc;
			r.t = now;
			r.sinceMount = static_cast<float>(now - s.mountedAt);
			r.dt = s.lastFrameDt;
			r.wallDt = s.recLastFrame != 0xFFFFFFFF && s.recLastT >= s.mountedAt ? static_cast<float>(now - s.recLastT) : 0.0f;
			s.recLastFrame = fc;
			s.recLastT = now;

			const auto& v = s.vehicle;
			const Vec3  fwd = BodyRotation(v.RenderRotation()).Col(1);  // as the pose's springs see it
			r.speedKmh = VMath::Dot(v.Velocity(), fwd) * 3.6f;
			r.throttle = s.lastThrottle;
			r.brake = s.lastBrake;
			r.steerIn = s.lastSteer;
			r.steerDeg = v.SteerAngle() * 57.29578f;
			r.roll = v.RollDeg();
			r.pitch = v.PitchDeg();
			r.leanTarget = v.LeanDeg();
			r.yawRate = v.YawRateDeg();
			r.wheels = static_cast<std::int8_t>(v.WheelsInContact());
			r.wheelsNear = static_cast<std::int8_t>(v.WheelsNearGround());
			r.compF = v.WheelCompression(0);
			r.compR = v.WheelCompression(1);
			r.airborne = v.AirborneSeconds();

			auto& pz = s.pose;
			r.accel = pz.accel;
			r.weight = s.riding ? 1.0f : 0.0f;
			r.mLean = pz.lean;
			r.mLift = pz.lift;
			r.mRoll = pz.roll * 57.29578f;
			r.speedLean = pz.speedLean;
			r.armShortL = pz.lastArmShort[0];
			r.armShortR = pz.lastArmShort[1];
			r.legShortL = pz.lastLegShort[0];
			r.legShortR = pz.lastLegShort[1];
			for (int k = 0; k < pz.seqN && k < 7; ++k) {
				r.points[k] = pz.seq[k];
			}
			r.inserting = Inserting();
			r.moving = GettingOnOrOff();

			const auto player = Player();
			const auto ref = CrateRef();
			const auto bikeRoot = ref ? ref->Get3D() : nullptr;
			const auto pRoot = player ? player->Get3D(false) : nullptr;
			if (player) {
				const auto proc = player->currentProcess;
				const auto mh = proc ? proc->middleHigh : nullptr;
				if (const auto cc = mh ? mh->charController.get() : nullptr) {
					r.ccState = static_cast<std::int32_t>(cc->context.m_currentState);
					r.fallTime = cc->fallTime;
					r.ccFlags = cc->flags;
				}
			}
			r.valid = bikeRoot && pRoot && pz.ok && pRoot == pz.actorRoot;
			if (!bikeRoot) {
				Recorder::Push(r);
				return;
			}
			const auto  B = ToXf(bikeRoot->world);
			const float bs = B.s != 0.0f ? B.s : 1.0f;
			const auto  toBike = [&](const Vec3& a_w) {
				const Vec3 l = B.R.Transposed() * (a_w - B.t) / bs;
				return Recorder::P3{ l.x, l.y, l.z };
			};
			const bool      split = s.parts.found && s.parts.root == bikeRoot;
			const Rider::Xf fork = split ? ToXf(s.parts.fork->world) : B;
			const Vec3      forkBase = split ? FromNi(s.parts.forkT) : Vec3{};
			const Vec3      gripL{ cfg.gripModel[0], cfg.gripModel[1], cfg.gripModel[2] };
			const Vec3      gripR{ -cfg.gripModel[0], cfg.gripModel[1], cfg.gripModel[2] };
			r.lGrip = toBike(Apply(fork, gripL - forkBase));
			r.rGrip = toBike(Apply(fork, gripR - forkBase));
			if (player) {
				r.playerPos = toBike(FromNi(player->data.location));
			}
			if (pRoot) {
				r.actorRoot = toBike(FromNi(pRoot->world.translate));
			}
			if (const auto cam = RE::PlayerCamera::GetSingleton(); cam && cam->cameraRoot) {
				r.camera = toBike(FromNi(cam->cameraRoot->world.translate));
			}
			if (r.valid) {
				const auto bone = [&](int a_i) {
					return pz.bones[a_i] ? toBike(FromNi(pz.bones[a_i]->world.translate)) : Recorder::P3{};
				};
				r.pelvis = bone(Rider::kPelvis);
				r.chest = bone(Rider::kChest);
				r.head = bone(Rider::kHead);
				r.lHand = bone(Rider::kLHand);
				r.rHand = bone(Rider::kRHand);
				r.lFoot = bone(Rider::kLFoot);
				r.rFoot = bone(Rider::kRFoot);
				// anything that changed her posed bones after our last write and before the frame was drawn
				if (pz.haveWritten) {
					for (int i = 0; i < Rider::kBoneCount; ++i) {
						const auto cur = PoseLocal(i);
						if (cur && !SameTransform(*cur, pz.written[i])) {
							++r.changedAfterWrite;
						}
					}
				}
			}
			Recorder::Push(r);
		}

		// ------------------------------------------------------------------ kneeling at the bike (build 49, 50)

		// X puts her weapon away; then, in one frame, she's put at the near side of the bike, the camera goes to its fixed place and the
		// game's own repair animation starts, and the list opens. Closing it lets her get up, then the screen closes.
		// The three animations take over from each other by themselves, and the last one ends by itself.
		bool PlayKneel(Idle a_which)
		{
			S().kneel.played = Platform::NowSeconds();
			return PlayIdle(a_which);
		}

		// Build 129: where the body of a motorcycle is that isn't the plugin's, from its model as it is drawn (ApplyTransform the other way round)
		bool BodyFrom3D(const RE::TESObjectREFR* a_ref, Vec3& a_pos, Quat& a_rot)
		{
			const auto root = a_ref->Get3D();
			if (!root) {
				return false;
			}
			const auto& cfg = Cfg();
			const Mat3  stored = FromNi(root->world.rotate);
			const Mat3  R = (cfg.renderTranspose ? stored.Transposed() : stored) * Quat::AxisAngle({ 0, 0, 1 }, -cfg.modelYawDeg * 0.017453293f).ToMat3();
			a_rot = Rider::ToQuat(R);
			a_pos = ToMetres(root->world.translate) - R * Vec3{ 0, 0, cfg.visualOffsetZ };
			return a_rot.IsFinite() && a_pos.IsFinite();
		}

		// Where she kneels: the engine within reach, on the side of the bike she's on, or on the other one if that won't do. Needs level ground at
		// the height of the bike's, room to stand, and nothing between that spot and the bike. Build 241: like a workbench of the game's this takes
		// her there from wherever she can use the prompt. Up to 240 a straight line from her to the spot had to be clear, hip high: a low wall she
		// looked over was enough for just the list, her standing where she was. And if neither side is level enough, ground that is less so will do.
		// a_why: why not (if there is a spot after all: what was wrong with those before it)
		bool FindKneelSpot(const RE::TESObjectREFR* a_bike, std::string& a_why)
		{
			auto&       k = S().kneel;
			Vec3        at3D;
			Quat        turned = S().vehicle.RenderRotation();
			if (S().repair.on && !S().repair.done && !BodyFrom3D(a_bike, at3D, turned)) {
				a_why = "the old motorcycle isn't drawn";
				return false;
			}
			const Mat3  R = BodyRotation(turned);
			const Vec3  right = Vec3{ R.Col(0).x, R.Col(0).y, 0 }.Normalized();
			const Vec3  fwd = Vec3{ R.Col(1).x, R.Col(1).y, 0 }.Normalized();
			// (build 234: on its stand the engine, about 40 units up, is that much further to the left)
			const Vec3  bike = ToMetres(a_bike->GetPosition()) - right * (std::sin(S().parked.stand.Lean()) * 40.0f / kUnitsPerMetre);
			const Vec3  her = ToMetres(Player()->GetPosition());
			const float beside = VMath::Dot(her - bike, right) * kUnitsPerMetre;  // + = on its right
			struct Ground
			{
				float upright, off;  // the least its slope may stand upright (1 = level), the most it may be higher or lower than the bike's, metres
			};
			a_why.clear();
			for (const auto& need : { Ground{ 0.85f, 0.3f }, Ground{ 0.7f, 0.55f } }) {
				for (const bool left : { beside < 0.0f, beside >= 0.0f }) {
					const float side = left ? -72.0f : 72.0f, along = left ? 11.0f : -3.0f;
					const Vec3  at = bike + (right * side + fwd * along) / kUnitsPerMetre;
					const auto  not_here = [&](const std::string& a_what) {
						a_why += std::format("{}{}: {}", a_why.empty() ? "" : "; ", left ? "left" : "right", a_what);
					};
					const auto ground = CastRay(at + Vec3{ 0, 0, 1.0f }, at - Vec3{ 0, 0, 1.0f });
					if (!ground.hit.hit) {
						not_here("no ground there");
						continue;
					}
					if (ground.hit.normal.z < need.upright || std::abs(ground.hit.point.z - bike.z) > need.off) {
						not_here(std::format("ground {:+.0f} units off the bike's, slope {:.2f}", (ground.hit.point.z - bike.z) * kUnitsPerMetre, ground.hit.normal.z));
						continue;
					}
					const Vec3 foot = ground.hit.point;
					if (const auto above = CastRay(foot + Vec3{ 0, 0, 0.1f }, foot + Vec3{ 0, 0, 1.9f }); above.hit.hit) {
						not_here(std::format("no room to stand there ({})", above.what));
						continue;
					}
					// build 139: the ground is the bottom now; kneeling her head is about 1.1 m up
					if (const float deep = WaterAt(foot + Vec3{ 0, 0, 0.05f }) - foot.z; deep > 0.7f) {
						not_here(std::format("the water is {:.2f} m deep there", deep));
						continue;
					}
					const Vec3 engine = bike + fwd * (along / kUnitsPerMetre) + Vec3{ 0, 0, 0.6f };
					if (const auto way = CastRay(foot + Vec3{ 0, 0, 0.8f }, engine); way.hit.hit) {
						not_here(std::format("something is between that spot and the bike ({})", way.what));
						continue;
					}
					k.bikeLeft = left;
					k.spot = ToGame(foot);
					k.heading = left ? std::atan2(right.x, right.y) : std::atan2(-right.x, -right.y);
					return true;
				}
			}
			return false;
		}

		// Build 242: she kneels down with the game's own movement, which starts with a step: 20.9 units forward and 4.5 to her left. Is there room
		// for it: can she stand that much back from the spot, and is nothing in between? The step is part of the pose in our copy of the file
		// (tools\posing\make_kneel_down.py says why), so she herself is on the spot, but for the first moment, in which she still just stands.
		bool FindStand(std::string& a_why)
		{
			auto& k = S().kneel;
			if (!FindIdle(Idle::kDown)) {
				a_why = "its idle isn't in Roadworthy.esp";
				return false;
			}
			const Vec3 spot = ToMetres(k.spot);
			const Vec3 fwd{ std::sin(k.heading), std::cos(k.heading), 0.0f }, right{ std::cos(k.heading), -std::sin(k.heading), 0.0f };
			const Vec3 at = spot + (right * 4.5f - fwd * 20.9f) / kUnitsPerMetre;
			const auto ground = CastRay(at + Vec3{ 0, 0, 0.6f }, at - Vec3{ 0, 0, 0.6f });
			if (!ground.hit.hit || ground.hit.normal.z < 0.7f || std::abs(ground.hit.point.z - spot.z) > 0.25f) {
				a_why = ground.hit.hit ? std::format("ground {:+.0f} units off the spot's, slope {:.2f}", (ground.hit.point.z - spot.z) * kUnitsPerMetre, ground.hit.normal.z) : "no ground";
				return false;
			}
			const Vec3 foot = ground.hit.point;
			if (const auto above = CastRay(foot + Vec3{ 0, 0, 0.1f }, foot + Vec3{ 0, 0, 1.9f }); above.hit.hit) {
				a_why = std::format("no room to stand ({})", above.what);
				return false;
			}
			const Vec3 behind = foot - fwd * 0.25f;  // her back
			if (const auto way = CastRay(spot + Vec3{ 0, 0, 0.8f }, behind + Vec3{ 0, 0, 0.8f }); way.hit.hit) {
				a_why = std::format("something is in the way ({})", way.what);
				return false;
			}
			k.stand = ToGame(Vec3{ foot.x, foot.y, spot.z });
			return true;
		}

		// Where the camera stands for that (KneelView.h). If something solid is in between, it comes closer along the same line.
		void SetKneelView(const RE::TESObjectREFR* a_bike)
		{
			using namespace KneelView;
			auto&       k = S().kneel;
			static REL::Relocation<RE::Setting*> wide{ REL::ID(2666592) };  // fDefaultWorldFOV:Display, what the third-person view uses
			const float fov = wide->GetKey() == "fDefaultWorldFOV:Display" ? std::clamp(wide->GetFloat(), 40.0f, 120.0f) : 70.0f;
			const auto [aside, away] = KneelView::Of(fov, k.bikeLeft, !S().repair.on);
			const float h = k.heading + kTurn;
			const Vec3  fwd{ std::sin(h) * std::cos(kDown), std::cos(h) * std::cos(kDown), -std::sin(kDown) };
			const Vec3  right{ std::cos(h), -std::sin(h), 0.0f };
			const Vec3  up = VMath::Cross(right, fwd);
			const Vec3  bikeRight = BodyRotation(S().vehicle.BalancedRotation()).Col(0);
			const Vec3  middle = ToMetres(a_bike->GetPosition()) + (Vec3{ 0, 0, kMiddle } - bikeRight * (std::sin(S().parked.stand.Lean()) * kMiddle)) / kUnitsPerMetre;  // build 234: leaning
			const Vec3  back = (up * kAbove - right * aside - fwd * away) / kUnitsPerMetre;
			const float full = back.Length();
			const Vec3  dir = back / full;
			const auto& cfg = Cfg();
			const auto  wall = CastRayLayer(middle, middle + dir * (full + cfg.camCollisionPadM), S().rayLayer, cfg.camLayerMask ? cfg.camLayerMask : ~0ull);
			const float dist = wall.hit.hit ? std::clamp(wall.hit.distance - cfg.camCollisionPadM, std::min(1.0f, full), full) : full;
			k.eye = ToGame(middle + dir * dist);
			k.look = RE::NiMatrix3(right.x, right.y, right.z, 0.0f, fwd.x, fwd.y, fwd.z, 0.0f, up.x, up.y, up.z, 0.0f);
			k.fixedView = true;
			const int off = SetViewHandlers(false);
			REX::INFO("kneeling: fixed view toward {:.0f} deg, 28 down, {:.0f} of {:.0f} units from the bike{}, for a {:.0f} degree lens; the player's own view was {:.0f} down; look controls off: {} of 2", WrapAngle(h) * 57.29578f,
				dist * kUnitsPerMetre, full * kUnitsPerMetre, wall.hit.hit ? std::format(" (in the way: {}, layer {})", wall.what, wall.layerHit) : std::string{}, fov, Player()->data.angle.x * 57.29578f, off);
		}

		// build 243: with just the list open her view is the player's own; while the mouse's pointer is on the list it stands still. Switched once each way.
		void HoldView(bool a_hold)
		{
			auto& k = S().kneel;
			if (k.fixedView || a_hold == k.heldView) {
				return;
			}
			k.heldView = a_hold;
			const int found = SetViewHandlers(!a_hold);
			REX::INFO("just the list: the view {} (look controls {}: {})", a_hold ? "stands still for the mouse" : "is the player's again", a_hold ? "off" : "on", found);
		}

		// forgets it all, the fixed view included; the player can look around again
		void EndKneel()
		{
			HoldView(false);
			if (S().kneel.fixedView) {
				SetViewHandlers(true);
			}
			S().kneel = {};
		}

		constexpr double kRepairSec = 2.5;  // build 129, the quest's repair: the wrench's three turns

		// what is heard meanwhile: the station's sounds for what goes in, a quarter of a second each, the last first
		constexpr BikeLook::Need kRepairSounds[]{ { BikeLook::kScrews, 1 }, { BikeLook::kSteel, 1 }, { BikeLook::kNuclear, 1 }, { BikeLook::kCircuitry, 1 }, { BikeLook::kCopper, 1 }, { BikeLook::kScrews, 1 } };

		// build 129: she can't kneel there: the same work in the same time, on her feet (UpdateKneel ends it)
		void WorkStanding()
		{
			S().repair.standing = true;
			S().repair.since = Platform::NowSeconds();
			ModifyMenu::PlayWork(kRepairSounds);
		}

		// the list without kneeling, as up to build 48
		void ListOnly(const std::string& a_why)
		{
			EndKneel();
			REX::INFO("kneeling: not now ({}); {}", a_why, S().repair.on ? "repaired standing up" : "just the list");
			RestoreCamera();
			if (S().repair.on) {
				WorkStanding();
				return;
			}
			ModifyMenu::ShowList();
		}

		void StartKneel(const RE::TESObjectREFR* a_bike)
		{
			auto&       k = S().kneel;
			const auto  player = Player();
			std::string why;
			k = {};
			if (!FindIdle(Idle::kWork) || !FindIdle(Idle::kTurn) || !FindIdle(Idle::kUp)) {
				why = "its idles aren't in Roadworthy.esp";
			} else if (RE::PowerArmor::ActorInPowerArmor(*player)) {
				why = "she's in power armor";
			} else if (player->IsSwimming()) {
				why = "she's swimming";
			} else {
				FindKneelSpot(a_bike, why);
			}
			if (!why.empty() && k.spot == RE::NiPoint3{}) {
				ListOnly(why);
				return;
			}
			if (player->weaponState != RE::WEAPON_STATE::kSheathed) {
				player->DrawWeaponMagicHands(false);
				REX::INFO("kneeling: putting her weapon away");
			}
			k.phase = Kneel::kReady;
			k.since = Platform::NowSeconds();
			k.before = player->GetPosition();
		}

		// she's on her feet again, or never went down: the screen closes
		void FinishKneel(const char* a_why)
		{
			EndKneel();
			RestoreCamera();
			ModifyMenu::Close(a_why);
		}

		// ---- the quest's repair (build 129)

		// The rideable motorcycle in the old one's place, exactly as that stands; it settles on its wheels like any. The old one goes once the rideable one is seen
		// (Quest.cpp). Agreed with Arli: it looks old, and every part that wears is at half: it works like new, but is worth repairing. In a save that
		// has one already (only made with the keys before this build), that one comes instead of a second, as it is.
		void RepairBike()
		{
			auto&      s = S();
			const auto old = s.repair.old.get();
			Vec3       p;
			Quat       q;
			if (s.repair.done) {
				return;
			}
			if (!old || !BodyFrom3D(old.get(), p, q)) {
				REX::ERROR("repair: the old motorcycle isn't there or isn't drawn; nothing changed");
				return;
			}
			const bool had = CrateRef() != nullptr;
			if (!(had ? MoveBikeOver(p, q, "the quest's repair") : CreateCrateRef(p, q, "the quest's repair"))) {
				REX::ERROR("repair: the rideable motorcycle couldn't be put there; nothing changed");
				return;
			}
			if (!had) {
				for (std::size_t i = 0; i < BikeLook::kParts; ++i) {
					if (BikeWear::Wears(i)) {
						BikeWear::lost[i][0] = 50.0f;
					}
				}
			}
			s.repair.done = true;
			const auto  turn = VMath::Dot(BodyRotation(q).Col(2), Vec3{ 0, 0, 1 });
			const auto& at = old->data.location;
			REX::INFO("repair: the {} motorcycle {:08X} stands in the old one's place at ({:.1f}, {:.1f}, {:.1f}), {:.1f} degrees off upright; condition {}", had ? "save's own" : "rideable", CrateRef() ? CrateRef()->GetFormID() : 0,
				at.x, at.y, at.z, std::acos(std::clamp(turn, -1.0f, 1.0f)) * 57.29578f, BikeWear::Conditions());
		}

		void EndRepair(const char* a_why);

		// She pressed Activate on the old motorcycle. The screen is the Modify one without its list: she kneels, and nothing can be saved until she's up.
		void StartRepair()
		{
			auto&      s = S();
			const auto old = Quest::ToRepair();
			const auto player = Player();
			if (!old || !player || s.riding || s.repair.on || s.modifyOpen || player->IsDead(false)) {
				return;
			}
			if (s.rayLayer < 0) {
				s.rayLayer = ResolveRayLayer();
			}
			s.repair = { .on = true, .since = Platform::NowSeconds(), .old = old->GetHandle() };
			const bool opens = ModifyMenu::OpenForWork();
			REX::INFO("repair: she is at the old motorcycle {:08X}{}", old->GetFormID(), opens ? "" : "; the screen can't be shown, repaired at once");
			if (!opens) {
				RepairBike();
				EndRepair("repaired without the screen");
			}
		}

		// the screen has closed: she's on her feet again, or it was broken off
		void EndRepair(const char* a_why)
		{
			auto& r = S().repair;
			if (!r.on) {
				return;
			}
			REX::INFO("repair: over ({}), {}", a_why, r.done ? "the motorcycle is hers" : "not done; she can try again");
			if (r.done) {
				Quest::Repaired();
				r = { .old = r.old };  // still left out of the rays: repaired on her feet, it may stand there half a second longer
			} else {
				r = {};
			}
		}

		void UpdateKneel(const RE::TESObjectREFR* a_bike)
		{
			auto&        k = S().kneel;
			const bool   repair = S().repair.on;  // build 129
			const double now = Platform::NowSeconds();
			const double passed = now - k.since;
			const bool   leaving = ModifyMenu::Leaving();
			const auto   player = Player();
			const auto   off = [&]() {
				const auto p = player->GetPosition();
				const auto d = p - k.spot;
				return std::format("{:.1f} units and {:.1f} degrees off the spot ({:+.1f} in height)", std::sqrt(d.x * d.x + d.y * d.y), std::abs(WrapAngle(player->data.angle.z - k.heading)) * 57.29578f, d.z);
			};
			const auto   gotUp = [&]() {
				if (AnimationDriven()) {
					k.stillFor = 0.0;
				} else if (k.stillFor == 0.0) {
					k.stillFor = now;
				} else if (now - k.stillFor > 0.5) {
					REX::WARN("kneeling: something got her up ({}); {}", off(), repair ? "the repair ends" : "the list stays");
					if (repair) {
						FinishKneel("something got her up");
					} else {
						EndKneel();
					}
					return true;
				}
				return false;
			};
			switch (k.phase) {
			case Kneel::kNone:
				HoldView(ModifyMenu::PointerShown());
				if (leaving) {
					FinishKneel("the list was closed");
				} else if (repair && S().repair.standing && now - S().repair.since >= kRepairSec) {
					S().repair.standing = false;
					RepairBike();
					FinishKneel("repaired on her feet");
				}
				return;
			case Kneel::kReady:
				{
					if (leaving) {
						FinishKneel("closed before she went down");
						return;
					}
					// Build 241 (up to 240: just the list): sneaking, she stands up first, as if the sneak key had been pressed (what the game's
					// SneakHandler does). For the game she stops at once, but her animation takes half a second. Begun in the middle of that, in third
					// person, kneeling was off its place and getting up didn't come (241's first tests).
					constexpr double kStandingUp = 0.6;
					if (player->IsSneaking() && now - k.stoodUp >= kStandingUp) {
						const auto pc = RE::PlayerControls::GetSingleton();
						k.stoodUp = now;
						REX::INFO("kneeling: standing up from sneaking (taken: {})", pc && pc->DoAction(RE::DEFAULT_OBJECT::kActionSneak, RE::ActionInput::ACTIONPRIORITY::kTry));
					}
					// the player's own view stays until her weapon is away, she's up from sneaking and has come to a stop
					const auto  at = player->GetPosition();
					const float moved = at.GetDistance(std::exchange(k.before, at));
					if (player->weaponState != RE::WEAPON_STATE::kSheathed || player->IsSneaking() || now - k.stoodUp < kStandingUp || moved > 0.05f) {
						if (passed > 2.5) {
							ListOnly(moved > 0.05f ? "she doesn't stand still" : player->IsSneaking() ? "she's still sneaking" : "her weapon isn't away");
						}
						return;
					}
					std::string why;
					if (!FindKneelSpot(a_bike, why)) {
						ListOnly(why);
						return;
					}
					EnterThirdPerson();
					if (const auto cam = Camera(); !cam || !cam->QCameraEquals(RE::CameraState::k3rdPerson)) {
						ListOnly("she isn't seen from outside");
						return;
					}
					const auto way = k.spot - at;
					REX::INFO("kneeling: put at the bike's {} side after {:.0f} ms, {:.0f} units away, {:.0f} degrees to turn{}", k.bikeLeft ? "left" : "right", passed * 1000.0,
						std::sqrt(way.x * way.x + way.y * way.y), std::abs(WrapAngle(player->data.angle.z - k.heading)) * 57.29578f, AnimationDriven() ? "; an animation already had hold of her" : "");
					if (!why.empty()) {
						REX::INFO("kneeling: not at the first spot looked at ({})", why);
					}
					std::string cramped;
					k.steps = FindStand(cramped);
					if (!k.steps) {
						REX::INFO("kneeling: no room for the step, so she's there kneeling at once ({})", cramped);
					}
					player->SetPosition(k.steps ? k.stand : k.spot, true);
					player->SetHeading(k.heading);
					QuietCharController();
					SetKneelView(a_bike);
					ApplyKneelView();  // the game has done its camera for this frame already
					k.phase = Kneel::kStart;
					k.since = k.next = now;
				}
				[[fallthrough]];
			case Kneel::kStart:
				if (k.tries > 0 && AnimationDriven()) {
					REX::INFO("kneeling: the animation began after {:.0f} ms (asked for {} times)", (now - k.since) * 1000.0, k.tries);
					// No room to kneel down: the game would blend her from standing into the pose over half a second, and the wrench comes
					// out at 1.13 s. One long step instead, so that she's simply there and at work.
					// With room: over that half second, for which our file holds the pose of its end (make_kneel_down.py), to where she stands a step
					// back and sets out; and she's put on the spot itself. Her bones follow that in the next frame (build 21), the one with the long step.
					k.skip = k.steps ? 0.55f : 1.0f;
					if (k.steps) {
						player->SetPosition(k.spot, true);
					}
					k.phase = k.steps ? Kneel::kDown : Kneel::kWork;
					k.since = now;
					k.next = now + (repair ? 1.5 : 4.0);
					if (!leaving && !repair) {
						ModifyMenu::ShowList();
					}
				} else if (now - k.since > 1.0) {
					player->currentProcess->StopCurrentIdle(player, false, false);
					ListOnly("the animation didn't start");
				} else if (const auto body = player->Get3D(false); now >= k.next && body && !body->GetAppCulled()) {
					// Coming from first person the game shows her body from outside a moment later, and until then what is asked for goes to her
					// first-person one. (Up to 241 it was asked for at once, lost, and asked for again after 0.1 s: she was seen standing.)
					PlayKneel(k.steps ? Idle::kDown : Idle::kWork);
					k.moved = 0.0f;
					++k.tries;
					k.next = now + 0.1;
				}
				return;
			case Kneel::kDown:
				// Her knee is down now and the file ends at 2.37 s. The game takes half a second from one animation to the next, so the next is asked
				// for before that, or the file would begin again. The list closed meanwhile: down, and up again.
				if (gotUp() || k.moved < 1.85f) {
					return;
				}
				REX::INFO("kneeling: she's down after {:.2f} s, {}", passed, off());
				if (leaving) {
					break;
				}
				PlayKneel(Idle::kWork);
				k.phase = Kneel::kWork;
				k.since = now;
				k.next = now + (repair ? 1.5 : 4.0);
				return;
			case Kneel::kWork:
				if (!k.measured && passed > 0.25) {
					k.measured = true;
					const auto pc = RE::PlayerCamera::GetSingleton();
					const auto root = pc ? pc->cameraRoot.get() : nullptr;
					REX::INFO("kneeling: she's at work, {}; camera drawn {:.2f} units off its place, {:.3f} off its direction, she's {:.0f} % visible", off(),
						root ? root->world.translate.GetDistance(k.eye) : -1.0f, root ? (RE::NiPoint3{ root->world.rotate[1].x - k.look[1].x, root->world.rotate[1].y - k.look[1].y, root->world.rotate[1].z - k.look[1].z }).Length() : -1.0f,
						pc ? pc->curPlayerVisible * 100.0f : -1.0f);
				}
				if (gotUp()) {
					return;
				}
				if (leaving || S().repair.done) {
					break;
				}
				if (repair && k.turning && now >= k.next) {
					RepairBike();  // the wrench's turns are over: the rideable one is there, and she gets up
					break;
				}
				if (now >= k.next) {
					if (repair) {
						ModifyMenu::PlayWork(kRepairSounds);
					}
					k.turning = !k.turning;
					PlayKneel(k.turning ? Idle::kTurn : Idle::kWork);
					k.next = now + (k.turning ? kRepairSec : 4.0 + std::fmod(now, 4.0));  // three turns, then 4 to 8 s of working
				}
				return;
			case Kneel::kUp:
				// it lasts 3.35 s (4.2 up to build 73) and ends by itself
				if ((passed > 1.0 && !AnimationDriven()) || passed > 6.0) {
					if (passed > 6.0) {
						REX::WARN("kneeling: getting up didn't end by itself; stopping it");
						player->currentProcess->StopCurrentIdle(player, false, false);
					}
					const auto high = player->currentProcess->middleHigh;
					REX::INFO("kneeling: she's up after {:.1f} s (the game's current idle: {:08X})", passed, high && high->currentIdle ? high->currentIdle->GetFormID() : 0);
					FinishKneel("she's up");
				}
				return;
			}
			// The list was closed while she's down. The game's graph has two places for these animations (DynamicLoopAnimation A and B in
			// MTBehavior.hkx) and blends from one to the other in half a second; until that's over there's no place for a third, and it's
			// lost. So if she has only just begun or ended a turn of the wrench, getting up waits for the end of that blend.
			if (now - k.played < 0.6) {
				return;
			}
			k.phase = Kneel::kUp;
			k.since = now;
			if (!PlayKneel(Idle::kUp)) {
				REX::WARN("kneeling: the game didn't take getting up; stopping the animation instead");
				player->currentProcess->StopCurrentIdle(player, false, false);
				FinishKneel("she's up");
			}
		}

		// the screen has closed without her getting up (the bike is gone, she got too far away, or died)
		void BreakOffKneel()
		{
			const bool down = S().kneel.phase >= Kneel::kStart;
			EndKneel();
			if (const auto player = Player(); down && player && player->currentProcess && !player->IsDead(false)) {
				REX::INFO("kneeling: broken off");
				player->currentProcess->StopCurrentIdle(player, false, false);
			}
			RestoreCamera();
		}

		// ------------------------------------------------------------------ the part being looked at lights up (build 51)

		// The game's own highlight, the one the power armor station uses (PowerArmorModMenu's HighlightWeaponPart, AEFD50): one effect
		// object for each shape goes on a list, under the list's own lock, and the renderer draws what is on it in yellow
		// (37A0E0). The list keeps the shapes alive, so it has to be emptied before the bike's 3D can go. The pause menu takes the
		// highlight away and brings it back by itself.
		namespace Highlight
		{
			void Off()
			{
				using clear_t = int (*)();
				using stop_t = void (*)(bool);
				static REL::Relocation<clear_t> clear{ REL::ID(2194809) };
				static REL::Relocation<stop_t>  stop{ REL::ID(2194804) };
				clear();
				stop(true);
			}

			// a_through: seen through whatever is in front, as at the station; otherwise what is in front hides it
			void On(bool a_through)
			{
				using on_t = void (*)(bool, bool);
				static REL::Relocation<on_t> on{ REL::ID(2194803) };
				on(false, !a_through);
			}

			void Add(RE::BSGeometry* a_shape)
			{
				using make_t = void* (*)(void*, RE::BSGeometry*);
				using unmake_t = void (*)(void*);
				using add_t = int (*)(void**);
				static REL::Relocation<make_t>   make{ REL::ID(2194796) };
				static REL::Relocation<unmake_t> unmake{ REL::ID(2194797) };
				static REL::Relocation<add_t>    add{ REL::ID(2194806) };
				void* effect = RE::malloc(0xA8);  // the size the game gives it; it starts with its reference count
				if (!effect) {
					return;
				}
				make(effect, a_shape);
				std::atomic_ref<std::int32_t> held(*static_cast<std::int32_t*>(effect));
				++held;
				add(&effect);
				if (--held == 0) {  // the list didn't take it
					unmake(effect);
					RE::free(effect);
				}
			}
		}

		// a_line: a BikeLook::Part, ModifyMenu::kHeadlightLine, kFlameLine, kBagsLine or kCoreLine, or -1 for none
		void LightUp(int a_line)
		{
			auto&      s = S();
			const auto bike = a_line >= 0 ? CrateRef() : nullptr;
			const auto root = bike ? bike->Get3D() : nullptr;
			const int  line = root ? a_line : -1;
			if (line == s.lit && root == s.litRoot) {
				return;
			}
			if (s.lit >= 0) {
				Highlight::Off();
			}
			s.lit = line;
			s.litRoot = root;
			if (line < 0) {
				return;
			}
			if (line == ModifyMenu::kHeadlightLine || line == ModifyMenu::kFlameLine) {
				REX::INFO("highlight: line {} of the list ({}), nothing", line, line == ModifyMenu::kFlameLine ? "the flame" : "the headlight");  // the lamp is part of the fork's shape, the flame's nozzle of the trim's
				return;
			}
			int        lit = 0;
			const auto add = [&](const char* a_name) {
				const auto object = root->GetObjectByName(RE::BSFixedString(a_name));
				const auto shape = object ? object->IsGeometry() : nullptr;
				for (const RE::NiAVObject* o = shape; o; o = o == root ? nullptr : o->parent) {
					if (o->GetAppCulled()) {
						return;  // not to be seen right now: the empty core slot
					}
				}
				if (shape) {
					Highlight::Add(shape);
					++lit;
				}
			};
			const bool core = line == ModifyMenu::kCoreLine;
			if (core) {
				add("MC_CoreShape");
			} else if (line == ModifyMenu::kFendersLine) {  // build 224: those that are on
				for (const auto& [name, which, with] : BikeMesh::kFenderShapes) {
					if (with) {
						add(name);
					}
				}
			} else if (line == ModifyMenu::kBagsLine) {  // build 185: nothing while there are none, they are hidden then
				for (const auto& [name, place] : BikeMesh::kBagShapes) {
					add(name);
				}
			} else {
				for (const auto& [name, part] : BikeMesh::kShapes) {
					if (static_cast<int>(part) == line) {
						add(name);
					}
				}
			}
			// She kneels in front of the bike, so what is in front hides the yellow. Only the core shines through: nearly all of it is
			// inside the tank.
			Highlight::On(core);
			REX::INFO("highlight: line {} of the list, {} shapes", line, lit);
		}

		// Build 44: the Modify button and screen are there while the bike is, the player is on foot beside it and alive.
		// While the screen is open the player's own controls are off, as while riding: the buttons it doesn't use
		// would otherwise still walk, sneak or open the Pip-Boy.
		void UpdateModifyMenu()
		{
			constexpr float kReach = 400.0f;
			auto&           s = S();
			const auto      player = Player();
			if (s.repairRequested.exchange(false)) {
				StartRepair();
			}
			// build 129: for the quest's repair it's the old motorcycle, until the rideable one stands there
			const auto old = s.repair.on && !s.repair.done ? s.repair.old.get() : RE::NiPointer<RE::TESObjectREFR>{};
			const auto bike = old ? old.get() : CrateRef();
			const bool can = bike && player && !s.riding && (!s.waitingFor3D || s.repair.on) && !s.mountWait.on && !player->IsDead(false) &&
			                 bike->GetPosition().GetDistance(player->GetPosition()) < kReach;
			const bool open = ModifyMenu::Update(can ? bike->GetHandle() : RE::ObjectRefHandle(), s.core.present ? s.core.charge : -1.0f);
			if (const auto parts = BikeWear::renewed.exchange(0); parts && bike) {
				BulletHoles::Remove(bike->Get3D(), parts);
				if (parts & (1u << BikeLook::kEngine)) {
					s.engineWater = {};  // build 142: no water in it any more either
				}
			}
			if (bike && Fenders::loose.exchange(false)) {  // build 224: a fender came off, and what hit it with it
				BulletHoles::Remove(bike->Get3D(), 0);
			}
			if (open != s.modifyOpen) {
				s.modifyOpen = open;
				if (open) {
					BlockPlayerInput(true, true);
					if (can) {
						StartKneel(bike);
					}
				} else if (!s.riding) {
					if (s.kneel.phase != Kneel::kNone) {
						BreakOffKneel();
					}
					HoldView(false);
					BlockPlayerInput(false);
				}
				if (!open) {
					EndRepair("the screen is closed");
				}
			} else if (open && can) {
				UpdateKneel(bike);
			} else if (!open && s.repair.on && Platform::NowSeconds() - s.repair.since > 3.0) {
				ModifyMenu::Close("it never opened");
				EndRepair("the screen didn't open");
			}
			LightUp(open && can ? ModifyMenu::LookedAt() : -1);
		}

		// Build 82, Arli: "if you try to get into a chair while riding or get into power armor while riding it should just say
		// 'Not while on the motorcycle'". Every furniture's activation (chairs, beds, workbenches, and power armor frames, which are
		// furniture too) goes through TESFurniture's Activate, its vtable slot 0x40 (ID 2198054: TESObjectREFR::ActivateRef calls it,
		// for her own button and for scripts alike). While she rides, hers is refused with that message and nothing else happens. Her
		// own Activate is off while riding anyway (build 46: no prompts, E / A only means the bike), so this answers a quest's script
		// or another mod putting her into one.
		using FurnitureActivateFn = bool (*)(RE::TESFurniture*, RE::TESObjectREFR*, RE::TESObjectREFR*, RE::TESBoundObject*, std::int32_t);
		FurnitureActivateFn g_originalFurnitureActivate{ nullptr };
		bool                FurnitureActivateHook(RE::TESFurniture* a_this, RE::TESObjectREFR* a_furniture, RE::TESObjectREFR* a_by, RE::TESBoundObject* a_object, std::int32_t a_count)
		{
			if (S().riding && a_by && a_by == Player()) {
				REX::INFO("furniture {:08X} (base {:08X}) not used: she's riding", a_furniture ? a_furniture->GetFormID() : 0u, a_this ? a_this->GetFormID() : 0u);
				RE::SendHUDMessage::ShowHUDMessage("Not while on the motorcycle", nullptr, false, false);
				return false;
			}
			return g_originalFurnitureActivate(a_this, a_furniture, a_by, a_object, a_count);
		}

		void PlayerUpdateHook(RE::Actor* a_this, float a_delta)
		{
			++S().actorCalls;
			if (S().riding && CrateRef() && !EndRideIfTaken(CrateRef(), "before the game's update") &&  // build 81c: not if the game took her off
				!LeaveBikeAtDoor(CrateRef(), "before the game's update")) {        // build 178: nor if a door is about to
				const bool atCore = S().insert.placed;  // build 93b: she was where her arms reach the core until now
				StepInsertView();
				// putting a core in seen through her eyes: she is put where her arms reach it before the game's own update too.
				// Build 93: the seat placement that was here ([Ride] PlaceBeforeUpdate, off since build 85 Test 2) is taken out; since
				// build 92 nothing moves her between the plugin's seat placements (PROGRESS.md, the clean-up list).
				if (const auto& v = S().insert; v.placed) {
					a_this->SetPosition(v.at, true);  // not the seat, but where her arms reach the core
					QuietCharController();
				} else if (atCore) {
					// Build 93b: the insert has just ended (StepInsertView). Up to build 92 the placement above put her back on the seat
					// here; without it the game's update of this one frame ran with her still at the core (build 93 Test 1). Once, as
					// getting on puts her on the seat.
					PlacePlayerAtSeat(SeatPosition());
					REX::INFO("core insert: over, she is back on the seat before the game's update");
				}
			}
			S().mainThread = std::this_thread::get_id();
			TurnViewWithBike(a_delta);  // build 247
			g_originalUpdate(a_this, a_delta);
			if (S().riding) {
				LeaveBikeAtDoor(CrateRef(), "after the game's update");  // build 178
			}
			g_gameDelta = a_delta;
			NoteFirstPersonCamera();  // build 79: the game's own first-person view of this update, before the bike moves
			RunFrameOnce('A');
			UpdateModifyMenu();
			PlaceFirstPersonView();  // build 79; first, so going back to the view from outside has its pitch back for PlaceRideCamera
			PlaceRideCamera();       // the bike has moved now
			NoteArmsOnBike();        // build 239
			ShowPipboyOnArm();       // build 244
		}
	}

	namespace
	{
		// Activate on the bike's reference: ask the frame update to get on
		class ActivateSink final : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent& a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				auto& s = S();
				const auto ref = a_event.objectActivated.get();
				const auto who = a_event.actionRef.get();
				if (ref && who && who == Player() && s.crate && ref == s.crate.get().get()) {
					++s.activations;
					s.mountRequested = true;
				} else if (ref && who && who == Player() && ref == Quest::ToRepair()) {
					s.repairRequested = true;  // build 129
				} else if (ref && who && who == Player()) {
					Quest::Pressed(ref);  // build 162
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void OnDataReady()
	{
		InstallCrashLog();  // again, so it's first in line after every other plugin has set up
		MapMarker::Ready();  // build 111: Arli's picture for the bike's map icon
		if (const auto problem = MountMove::Load(Platform::PluginDirectory() + "Roadworthy_Mounts.bin"); problem.empty()) {  // build 179
			REX::INFO("getting on and off: the movements are read ({:.2f} s from behind, {:.2f} from the left, {:.2f} from the right; off {:.2f})", MountMove::Get(0)->length, MountMove::Get(1)->length, MountMove::Get(2)->length,
				MountMove::Get(MountMove::kOffLeft)->length);
		} else {
			REX::ERROR("getting on: Roadworthy_Mounts.bin beside the plugin can't be used, {}; she gets on and off at once", problem);
		}
		ModifyMenu::Register({ ListCarriedCores, ChangeCore });
		{
			// build 76: the headlight's types and their light records
			std::string missing;
			for (std::size_t i = 0; i < Headlight::kTypes; ++i) {
				if (!LampRecord(i)) {
					missing += std::format(" {}", Headlight::kKinds[i].name);
				}
			}
			REX::INFO("headlight: {} types{}", static_cast<std::size_t>(Headlight::kTypes), missing.empty() ? ", all light records there" : "; light records missing:" + missing);
		}
		Holotape::Register();
		Quest::Register();  // build 122
		Salvage::Register();  // build 249
		Saddlebags::Listen();  // build 185
		Gunfire::Listen();
		static ActivateSink sink;
		static bool         done = false;
		if (done) {
			return;
		}
		if (const auto src = RE::TESActivateEvent::GetEventSource()) {
			src->RegisterSink(&sink);
			done = true;
			REX::INFO("registered for activation events (Activate on the bike gets on)");
		} else {
			REX::ERROR("activation event source unavailable: she can't get on");
		}
	}

	RE::TESObjectREFR* Bike() { return CrateRef(); }

	void Install()
	{
		g_gameMainThread = std::this_thread::get_id();  // F4SE loads plugins on the game's main thread
		S().hudOn = Cfg().showHud;  // also writes Roadworthy.ini defaults on first run
		InstallCrashLog();
		ConfigureRecorder();

		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::PlayerCharacter[0] };
		g_originalUpdate = reinterpret_cast<UpdateFn>(vtbl.write_vfunc(kUpdateVfunc, reinterpret_cast<std::uintptr_t>(&PlayerUpdateHook)));
		REX::INFO("hooked PlayerCharacter vfunc 0x{:X} (Actor::Update)", kUpdateVfunc);

		g_originalAnimUpdate = reinterpret_cast<AnimUpdateFn>(vtbl.write_vfunc(0x9F, reinterpret_cast<std::uintptr_t>(&AnimUpdateHook)));

		REL::Relocation<std::uintptr_t> tpsVtbl{ RE::VTABLE::ThirdPersonState[0] };
		g_originalCamStateUpdate = reinterpret_cast<CamStateUpdateFn>(tpsVtbl.write_vfunc(0x0B, reinterpret_cast<std::uintptr_t>(&CamStateUpdateHook)));
		g_originalCamGetTranslation = reinterpret_cast<CamGetTranslationFn>(tpsVtbl.write_vfunc(0x0D, reinterpret_cast<std::uintptr_t>(&CamGetTranslationHook)));
		REX::INFO("hooked ThirdPersonState vfuncs 0xB (Update) and 0xD (GetTranslation) for the riding camera");
		REX::INFO("hooked PlayerCharacter vfunc 0x9F (UpdateAnimation)");

		REL::Relocation<std::uintptr_t> hudVtbl{ RE::VTABLE::HUDMenu[0] };
		g_originalHUDAreas = reinterpret_cast<HUDAreasFn>(hudVtbl.write_vfunc(0x13, reinterpret_cast<std::uintptr_t>(&HUDAreasHook)));
		REX::INFO("hooked HUDMenu vfunc 0x13 (AppendShaderFXInfos) for the CORE meter");
		REL::Relocation<std::uintptr_t> furnVtbl{ RE::VTABLE::TESFurniture[0] };
		g_originalFurnitureActivate = reinterpret_cast<FurnitureActivateFn>(furnVtbl.write_vfunc(0x40, reinterpret_cast<std::uintptr_t>(&FurnitureActivateHook)));
		const bool furnAsKnown = reinterpret_cast<std::uintptr_t>(g_originalFurnitureActivate) == REL::Relocation<std::uintptr_t>{ REL::ID(2198054) }.address();
		REX::INFO("hooked TESFurniture vfunc 0x40 (Activate): no furniture or power armor while riding (build 82); it was {}",
			furnAsKnown ? "the game's own (ID 2198054)" : "NOT the game's own: another mod's hook, called on from ours");
		Gunfire::Install();
		InstallFirstPersonHooks();  // build 79
		InstallSeatedHook();        // build 83
		InstallFootPlacementHook(); // build 92
		InstallFadeInsideAskHook(); // build 99
		InstallNoCommandPromptHook();  // build 172
		InstallAutoDoorAskHook();      // build 178
		InstallLookAfterDrawing();  // build 90
		InstallPassengerHook();     // build 158
		InstallStayOutHooks();      // build 238
		InstallArmsWidthHook();     // build 239
		Saddlebags::Install();      // build 184
		MapMarker::Install(&Bike);   // build 110
		RidePerks::Install();        // build 225
		Quest::Install();            // build 161
		HotRodder::Install();        // build 214
		Salvage::Install(&DaysPassed);  // build 249

		if (const auto ser = F4SE::GetSerializationInterface()) {
			ser->SetUniqueID(kCoSaveID);
			ser->SetSaveCallback(OnSave);
			ser->SetLoadCallback(OnLoad);
			ser->SetRevertCallback(OnRevert);
			REX::INFO("co-save callbacks registered");
		} else {
			REX::ERROR("F4SE serialization interface unavailable; the crate won't persist");
		}
	}

	namespace
	{
		// what riding, kneeling, putting a core in and the Modify screen change in the game, put back (each only if it was changed),
		// and the plugin's hold on the world let go: before a save is loaded, and when a new game starts (build 81c)
		void PutBackBeforeAnotherGame(const char* a_why)
		{
			auto& s = S();
			if (s.riding) {
				REX::INFO("riding ends: {}", a_why);
				s.riding = false;
			}
			ForgetPassenger(a_why);  // build 158
			LetCompanionsFight(a_why);  // build 238
			s.passenger.noBody = 0;
			ModifyMenu::Close(a_why);
			LampOff(a_why);
			TailOff();
			FlameOff(a_why);  // build 189
			LightUp(-1);
			EndKneel();  // the game puts her where that save (or the new game) has her
			StopInsert(false);
			s.mountWait = {};  // build 89
			s.mount = {};      // build 179
			DropPendingLook();  // build 90
			BlockPlayerInput(false);
			RestoreCamera();
			PutFirstPersonBodyBack();  // build 79: her first-person body as it was, if she rode seen through her eyes
			s.fp = {};
			StopEngineSound(false);
			StopTyreSound(0);
			StopWaterSound(0, a_why);
			s.waterSound.hearing = {};
			s.engineWater = {};
			s.heat = {};  // build 232: cold
			s.tyre.air = 0.0f;
			s.pose = {};
			s.stand = {};  // build 160
			s.parked = {};  // build 234
			s.vehicle.SetStandTilt(0.0f);
			s.crate.reset();  // don't touch references while a load or a new game is starting
			s.rayLayer = Cfg().rayLayer;
		}
	}

	void OnPreLoadGame()
	{
		PutBackBeforeAnotherGame("a save is being loaded");
	}

	void OnPostLoadGame()
	{
		S().lastPendingCheck = 0.0;  // respawn check on the next frame
		S().leftoverScanDue = true;  // build 22
		Saddlebags::Tell("in the loaded save");  // build 184
	}

	void OnNewGame()
	{
		// build 81c: F4SE sends nothing when the game quits to the main menu, so after quitting there while riding a new game came
		// with her controls still off (walking, the Pip-Boy, activating): up to build 81 only the plugin's own state was cleared
		// here. A save loaded from there was fine (the above runs first).
		PutBackBeforeAnotherGame("a new game is starting");
		OnRevert(nullptr);
	}

	// Build 18: the game saves the bike reference like any other object; the co-save names it and keeps its exact
	// placement and the core. (Up to build 17 the reference was removed here and a new one made after the save,
	// which left one dead reference in the save every time.) Getting off first stays for now: riding through a save
	// needs its own design.
	void OnPreSaveGame()
	{
		auto& s = S();
		if (s.riding) {
			Dismount("game save");
			RE::SendHUDMessage::ShowHUDMessage("Got off the bike to save", nullptr, false, false);
		}
		Saddlebags::Tell("saved");  // build 184
		if (const auto ref = CrateRef()) {
			RememberPlacement();
			REX::INFO("game save: bike {:08X} stays in the world and goes into the save ({}, persistent {})", ref->GetFormID(), BikeCellState(ref),
				IsPersistentRef(ref) ? "yes" : "no");
		} else if (s.awaitingSavedBike) {
			REX::INFO("game save: bike {:08X} from the loaded save still isn't loaded; the co-save names it again", s.savedBikeID);
		}
	}
}
