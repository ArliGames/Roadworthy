#pragma once

#include <array>
#include <cstdint>
#include <string>

// All tunables live in Data\F4SE\Plugins\Roadworthy.ini. Missing keys are
// written with their defaults on load. F10 reloads.
struct Settings
{
	// [Vehicle]
	std::uint32_t crateFormID{ 0x0017935A };  // Motorcycle01_Static (STAT, Fallout4.esm), Motorcycle_Dirty.nif
	float         mass{ 220.0f };             // kg
	float         length{ 2.8f };             // m, body Y (for inertia and dismount spots)
	float         width{ 0.6f };              // m, body X
	float         height{ 0.6f };             // m, body Z (mounts sit at -height/2)
	float         gravity{ 9.81f };
	float         linearDamping{ 0.05f };   // 1/s
	float         angularDamping{ 0.5f };   // 1/s
	float         dragCoeff{ 0.4f };        // N per (m/s)^2
	float         visualOffsetZ{ -0.76f };  // m, model origin (base of the bike) relative to body centre (body Z)
	float         modelYawDeg{ 180.0f };    // the bike model's front is its -Y end
	float         spawnDistance{ 3.0f };    // m in front of the player
	bool          useSplitMesh{ true };     // use the split mesh (moving wheels and fork) from splitPlugin; false = vanilla crateFormID
	std::string   splitPlugin{ "Roadworthy.esp" };
	std::uint32_t splitFormID{ 0x801 };    // ACTI in splitPlugin (local form ID): the rideable bike (0x800 = the old STAT)
	bool          keyframedBody{ true };   // build 11: the bike's Havok body is keyframed (moved only by us, no gravity); 0 = left as the mesh makes it (dynamic)

	// [Wheels] visual animation of the split mesh's parts (no effect on the physics)
	bool  animateParts{ true };
	float visualWheelRadius{ 0.354f };  // m, tyre radius measured from the mesh (spin = distance / radius)
	float spinSign{ 1.0f };             // -1 if the wheels turn backwards
	float steerVisualScale{ 1.0f };     // handlebar turn = physics steering angle x this
	float steerVisualMaxDeg{ 40.0f };   // handlebar turn limit
	float forkRakeDeg{ 33.3f };         // steering axis tilt back from vertical (from the mesh)
	bool  suspensionVisual{ true };     // wheels follow their suspension compression
	float frontTravelUpM{ 0.08f };      // m, front wheel travel limits (vertical)
	float frontTravelDownM{ 0.06f };
	float rearTravelM{ 0.03f };         // m, rear wheel travel up/down (hardtail: hidden under the fender)
	float suspensionVisualRate{ 25.0f };// 1/s, smoothing of the visual wheel travel
	float modelAxleZ{ 0.356f };         // m, axle height above the model's base (from the mesh)

	// [Suspension]
	int   wheels{ 2 };           // 2 = motorcycle (centreline), 4 = car-like corners
	float frontWheelY{ 1.07f };  // m ahead of the body centre (front tyre contact)
	float rearWheelY{ -1.0f };   // m (rear tyre contact)
	float wheelbase{ 2.07f };    // m, used by the steering model (front - rear)
	float track{ 0.8f };         // m, left-right distance (4 wheels only)
	float restLength{ 0.25f };   // m
	float wheelRadius{ 0.31f };  // m
	float rayStartAbove{ 0.3f }; // m, suspension rays start this far above the mount point
	float springK{ 11000.0f };   // N/m per wheel (~10 cm sag with two wheels)
	float damperC{ 1900.0f };    // N s/m per wheel (~0.85 of critical for 110 kg per wheel)
	float probeExtra{ 0.25f };   // m, ground is still "near" this far below full droop (no spring force)
	float floorClearance{ 0.15f };  // m, hard floor: the body bottom never gets closer than this to the ground
	float stepMax{ 0.5f };          // m, ground up to this far above the hard floor is climbed; higher counts as a wall
	float stepLiftRate{ 3.0f };     // m/s, how fast the hard floor lifts the body onto a step

	// [Tyres]
	float corneringStiffness{ 4000.0f };  // N per m/s lateral slip, per wheel
	float mu{ 1.0f };                     // friction circle
	float maxDriveForce{ 1500.0f };       // N total, rear wheels
	float reverseForce{ 600.0f };         // N total, rear wheels
	float brakeForce{ 2500.0f };          // N total, all wheels
	float rollingResistance{ 0.015f };    // fraction of normal load
	float engineBrakeForce{ 400.0f };     // build 119: N, the engine holding the bike back with the throttle closed (0 = coasts, as up to build 118) ...
	float engineBrakeTopShare{ 0.5f };    // ... this share of it at the top speed (stronger low down, like a low gear)
	float engineBrakeFadeKmh{ 11.0f };    // ... fading out below this speed, so it rolls to a stop
	float engineBrakeThrottle{ 0.15f };   // ... and with the throttle open this far it's gone
	float diveSquat{ 0.5f };              // build 120: the share of the real nose dip braking and lift accelerating (0 = none, as up to build 119)
	float holdSlopeDeg{ 6.0f };           // standing with nothing pressed, the bike stays put on slopes up to this
	float maxSteerDeg{ 25.0f };
	float steerReduceSpeed{ 20.0f };      // m/s at which steering is reduced to steerReduceTo
	float steerReduceTo{ 0.4f };
	float steerRate{ 3.0f };              // full-lock fractions per second
	float maxSpeedKmh{ 70.0f };           // throttle fades out towards this speed

	// [Wheelspin] the rear tyre turning faster than the bike moves
	bool  spinEnabled{ true };
	float spinMaxKmh{ 45.0f };       // brake + full throttle at a standstill: how fast the tyre spins
	float spinFromThrottle{ 0.5f };  // brake + throttle: below this the engine only revs
	float spinSwingDeg{ 70.0f };     // deg/s, how fast the back swings round at full steering while the tyre spins
	float spinLooseKmh{ 30.0f };     // flooring it: the tyre turns at least this fast until the bike has caught up, on dirt
	float spinRoadKmh{ 14.0f };      // and on hard ground
	float tailOutMaxDeg{ 20.0f };     // build 121: while the rear tyre spins the tail may step out this far on dirt (0 = never, as up to build 120)
	float tailOutHardGround{ 0.4f };  // ... this share of it on hard ground
	float tailOutFullAtG{ 0.25f };    // ... all of it from this much sideways (g) in the turn
	float tailOutSpinMS{ 4.0f };      // ... and from the tyre spinning this fast (m/s)
	float tailOutHz{ 1.3f };          // ... it steps out and back on a spring this quick
	float tailOutDamping{ 0.35f };    // ... and this damped (lower swings further past straight as it catches)

	// [HandBrake] build 202: one button is the hand brake and the drift (Space, LB): the rear wheel locked while it's held
	bool  handBrakeEnabled{ true };
	float handBrakeForce{ 1100.0f };         // N: how hard the locked rear wheel slows the bike (the brake: 2500, both wheels)
	float handBrakeSlideDeg{ 36.0f };        // how far the tail comes out at full steering, on dirt ...
	float handBrakeSlideHardGround{ 0.65f }; // ... this share of it on hard ground
	float handBrakeSlideHz{ 0.9f };          // ... on a spring this quick
	float handBrakeSlideDamping{ 0.7f };     // ... and this damped
	float handBrakeTurnG{ 0.75f };           // g sideways: what the front tyre alone turns the bike's path with meanwhile

	// [Water] build 139: the wheels go through water to the bottom. Depth: from the bottom of the standing bike's wheels to the surface
	float waterDeepM{ 1.3f };           // m: deeper than this the engine dies and she's off (1 in build 139; 1.3: where she begins to swim)
	float waterDrag{ 170.0f };          // N per (m/s)^2 at 1 m deep: what the water holds the bike back with ...
	float waterDragPower{ 3.3f };       // ... and how steeply that grows with the depth (at the axle, 0.35 m, a thirtieth of it)
	float waterMaxSlowMS2{ 12.0f };     // m/s^2: never more than this, or riding into it fast would be like a wall
	float waterSinkDrag{ 480.0f };      // N per (m/s)^2 at 1 m deep, up and down: the bike sinks at about 2 m/s
	bool  waterSplashes{ true };        // build 140: the wheels splash (WaterSplash.h) ...
	float waterSplashSize{ 1.0f };      // ... this much bigger or smaller
	bool  waterSound{ true };           // ... and are heard (with [Sound] Enabled)
	float waterEngineFromM{ 0.35f };    // m: build 142: in deeper water than this it gets into the running engine (WaterEngine.h) ...
	float waterEngineTime{ 1.0f };      // ... how many times as long it takes to fill up and break (0 = water never gets in)
	float waterEngineWear{ 20.0f };     // ... percent of its condition the engine loses on the way to full
	int   waterSoundAttenuation{ 0 };   // hundredths of a dB quieter (or, below 0, louder) than WaterSplash::BedAt says

	// [Handling] arcade assists (0 = pure physics, 1 = full assist)
	float assist{ 0.85f };          // share of grip/yaw handled by the assists instead of per-tyre forces
	float gripRate{ 10.0f };        // 1/s, how fast sideways sliding is cancelled
	float yawResponse{ 8.0f };      // 1/s, how fast the turn rate follows the steering
	float maxYawRateDeg{ 110.0f };  // deg/s cap on turning speed
	float uprightK{ 40.0f };        // 1/s^2, self-righting towards the ground normal
	float uprightD{ 10.0f };        // 1/s, damping of roll/pitch wobble
	float airUpright{ 0.4f };       // share of the self-righting used in the air (towards world up)
	float maxTiltDeg{ 25.0f };      // roll/pitch never strays more than this from the target attitude while on the ground
	float maxLeanDeg{ 35.0f };      // lean into turns, target = atan(v * turnRate / g)
	float leanRate{ 4.0f };         // 1/s, smoothing of the lean target
	float leanMinSpeed{ 2.0f };     // m/s, no lean below this (fades in up to twice this)
	float normalSmoothing{ 6.0f };  // 1/s, low-pass on the ground normal (0 = raw, as in builds up to phase 3 build 2)
	float rollFollowGround{ 0.0f }; // 0 = balance against gravity, 1 = against the ground normal (old behaviour)
	float balanceRate{ 8.0f };      // 1/s, how fast a two-wheeler rolls back to its lean target
	float maxTiltRateDeg{ 150.0f }; // deg/s cap on roll/pitch rate

	// [Rider] procedural riding pose (points are in the bike model's own units/axes: front is -Y, left is +X)
	bool  poseEnabled{ true };
	int   posePoints{ 7 };          // where the pose is applied: 1 after the player's animation update (2 camera update: not called any more; 4 post-animation callback: taken out in build 100, the game's animation wrote over it every frame; 8 is unused since build 21: the pass after the bike and she are placed always runs)
	float poseUpright{ 0.7f };      // share of the bike's lean the upper body takes back out
	float poseLeanDeg{ 23.0f };     // upper body lean towards the bars
	float poseHeadLevel{ 0.8f };
	float poseFingerDownDeg{ -1.5f };
	float poseWristBack{ 6.4f };    // units
	float posePalmGap{ 3.29f };
	float poseAnkleUp{ 7.0f };
	float poseAnkleBack{ 4.0f };
	float poseKneeOut{ 0.5f };          // build 77 (Arli chose it on pictures): the knees in towards the bike; 1 up to build 76
	float poseElbowOut{ 0.55f };
	float poseFingerTipBendDeg{ 0.0f };  // build 81: the fingertips bent onto the grip (Rider::Params); 25 in build 81 (C), 0 since 81b (Arli: "bent in too much")
	float poseThumbBendDeg{ 0.0f };      // build 81: and the thumb (its last two joints, 2 to 3); 50 in build 81, 0 since 81b
	// secondary motion (all springs: frequency Hz, damping 1 = no overshoot)
	float accelLeanDegPerG{ 8.0f };   // upper body leans back this much per g of acceleration (forward when braking)
	float maxAccelLeanDeg{ 5.0f };
	float speedLeanDeg{ 4.0f };        // extra forward lean when cruising
	float speedLeanFullKmh{ 50.0f };   // ... reached at this speed
	bool  rootFromActor3D{ false };     // place the skeleton from the actor's own 3D root (no fore/aft slide with speed)
	float torsoFreqHz{ 2.0f };
	float torsoDamping{ 0.5f };
	float bounceGain{ 1.0f };          // rider's lag behind the bike's vertical motion (1 = like a loose body)
	float bounceFreqHz{ 3.0f };
	float bounceDamping{ 0.35f };
	float maxBounceUnits{ 3.0f };
	float leanLagFreqHz{ 2.5f };       // upper body follows the bike's roll a little late
	float leanLagDamping{ 0.6f };
	float clavicleDownDeg{ 0.0f };    // collarbones down / back from how she stands
	float clavicleBackDeg{ 0.0f };
	float shoulderReachDeg{ 30.0f };
	bool  poseFromRest{ true };         // solve from the skeleton's rest pose (no idle animations leaking through)   // collarbone swing towards a grip that is out of reach
	float poseHipsBackDeg{ 4.3f };      // build 79b: her hips tilted back from the rest pose, as the game's standing animation had them seen from outside
	float headTurnPerYawRate{ 0.35f }; // head looks into turns: degrees per degree/second of yaw rate
	float maxHeadTurnDeg{ 25.0f };
	float headTurnRate{ 4.0f };        // 1/s smoothing
	float reverseHeadTurnDeg{ 70.0f };  // build 77: rolling backwards she looks back over a shoulder this far (0 = she doesn't) ...
	float reverseTorsoTurnDeg{ 15.0f }; // ... and the upper body turns this far with it (at most 25: further takes a hand off its grip)
	float bumpPitchDegPerG{ 4.0f };    // upper body nods forward when the bike drops onto a bump

	// [Camera] riding camera (third person)
	bool  camEnabled{ true };
	bool  camLowerBones{ true };        // move the skeleton's camera bones (Camera, CamTarget) down to the look-at point
	bool  camOverridePosition{ true };  // also place the camera ourselves (distance, collision)
	std::string camBone1{ "Camera" };
	std::string camBone2{ "CamTarget" };
	float camPivotHeightM{ 1.35f };     // look-at point above the ground under the bike (about the rider's chest)
	float camDistanceM{ 4.0f };
	float camMinDistanceM{ 1.5f };
	float camMaxDistanceM{ 9.0f };
	float camZoomInfluence{ 1.0f };     // how much the game's zoom (mouse wheel) changes the distance
	float camDefaultPitchDeg{ 12.0f };  // look down this much when getting on (0 = keep)
	float camPitchSign{ 1.0f };         // flip if getting on makes the camera look up
	float camVerticalLagRate{ 8.0f };   // 1/s, the look-at point follows bumps this fast (0 = rigid)
	bool  camCollision{ true };
	float camCollisionPadM{ 0.25f };
	float camCollisionStartM{ 0.8f };
	std::string camCollisionLayers{ "1,2,9,10,13,17,29" };  // only these collision layers stop the camera (static, animstatic, trees, props, terrain, ground, large clutter)
	std::uint64_t camLayerMask{ 0 };                       // parsed from camCollisionLayers   // the wall check starts this far behind the look-at point (clear of rider and bike)
	// riding seen through her own eyes (build 79): how far she can look, from her head (almost level on level ground since
	// build 79b; build 79 had it about 5 deg down, with 35 and 50)
	float fpLookSideDeg{ 65.0f };      // build 104: 65 and 30 (Arli's ini trial, 2026-12-16: "The INI positions seem fine"); were 90 and 55
	float fpLookSideDownDeg{ 23.0f };  // build 236: 23 (30 up to 235: some first-person sleeves end nearer the hand than the vault suit's, and at full lock their
	                                   // open end showed; now only a corner of it, Arli: "doesn't need the open arm completely out of the picture"). Build 81b: how far aside looking all the way down (narrowing from fpLookSideDeg looking level), so the
	                                   // open ends of her first-person sleeves stay out of view (LookLimit.h; open_ends.py: with 65 and 30 none
	                                   // shows with the bars at full lock; 55 left one at full lock); 90 = as up to build 81
	float fpLookDownDeg{ 39.0f };
	float fpLookUpDeg{ 46.0f };
	float fpStartDownDeg{ 22.0f };  // build 79b: where the view starts each time it goes to her eyes (Arli's screenshot)
	bool  fpArms{ true };           // build 80: her first-person arms posed as her body's arms, on the grips (false: the game's own, as up to 79c)
	bool  fpBars{ true };           // build 80e: a copy of the handlebar drawn with those arms, so her hands go round the grips (false: as 80d)
	bool  hideCrosshair{ true };        // hide the aiming dot while riding
	float camCollisionRecoverRate{ 4.0f };
	std::array<float, 3> pelvisModel{ 0.0f, 29.0f, 72.0f };
	std::array<float, 3> gripModel{ 31.02f, -2.78f, 90.30f };     // left grip, where her palm holds it (the right one is mirrored); build 81b: 1.4 units further in
	                                                              // along the grip (32.05, -2.26, 89.5 before), her index finger by the switch housing
	std::array<float, 3> gripAxisModel{ 0.7339f, 0.3684f, -0.5707f };  // left grip, pointing outwards
	std::array<float, 3> pegModel{ 28.5f, -2.5f, 31.5f };          // left foot peg
	std::array<std::string, 59> boneNames;                          // [RiderBones], defaults from RiderPose

	// [Sound] Arli's engine loop and tyre sounds (records in Roadworthy.esp, wavs in Data\Sound\FX\Roadworthy).
	// The game holds the playback rate between 0.1 and 2.
	bool          soundEnabled{ true };
	std::string   soundPlugin{ "Roadworthy.esp" };
	std::uint32_t soundFormID{ 0x802 };        // MC_EngineLPM
	int           soundFlags{ 0x10 };          // BSAudioManager usage flags
	float         soundPitchIdle{ 1.0f };      // playback rate when stopped (1 = as recorded)
	float         soundPitchMax{ 1.9f };       // at top speed with full throttle
	float         soundPitchThrottle{ 0.35f }; // how much of that comes from the throttle, the rest from the speed
	float         soundPitchRate{ 4.0f };      // 1/s smoothing
	float         soundSpinDownSec{ 0.8f };    // after getting off: pitch falls, then the loop fades out
	int           soundAttenuation{ 400 };     // engine at full throttle: hundredths of a dB below the file's own loudness (higher = quieter)
	int           soundIdleAttenuation{ 700 }; // this much quieter still when idling
	// build 118: the engine in the air (no tyre holds it back): it follows the throttle alone, and landing pulls it back
	bool          soundAirRevs{ true };
	float         soundAirDelaySec{ 0.15f };   // both wheels off the ground this long first (a bump doesn't count)
	float         soundAirRiseRate{ 8.0f };    // 1/s: how fast the revs climb in the air with the throttle open
	float         soundAirFallRate{ 4.0f };    // 1/s: how fast they fall in the air with it closed
	float         soundLandRate{ 12.0f };      // 1/s: how fast landing pulls them back to the road's
	float         soundLandSec{ 0.3f };        // for this long after landing
	// build 118: a short tyre chirp at a landing with the engine's revs off the road's
	bool          landingChirp{ true };
	float         landingChirpMinGap{ 0.15f }; // the revs this far off the road's (a share of idle .. top pitch)
	float         landingChirpSec{ 0.3f };     // the chirp's length, then it fades out
	bool          tyreSoundEnabled{ true };
	std::uint32_t tyreSquealID{ 0x803 };       // MC_TireSqueal: skidding on a hard surface
	std::uint32_t tyreDirtID{ 0x804 };         // MC_TireDirt: skidding on dirt/grass, or landing on it
	int           tyreSquealAttenuation{ 700 };
	int           tyreDirtAttenuation{ 300 };
	float         tyreMinKmh{ 30.0f };         // no braking or sliding skid starts below this speed (build 74, was 15); a spinning rear tyre squeals at any speed
	float         tyreSlideMS{ 1.5f };         // sliding sideways this fast is a skid (the tyres let go at about 1)

	// [Physics]
	float substepHz{ 120.0f };
	int   maxSubsteps{ 8 };
	float resetSpeed{ 60.0f };         // m/s
	float noContactResetSec{ 3.0f };

	// [Ride]
	float mountDistance{ 4.0f };   // m, further from the bike than this she doesn't get on after putting her weapon away
	float seatHeight{ 0.17f };     // m above the body centre (seat top, ~0.93 m above the bike's base)
	float seatOffsetY{ -0.35f };   // m along the body, + forward
	float headingFollow{ 6.0f };   // 1/s, how fast the player (and so the camera) turns to the crate heading
	bool  bikeCollisionWhileRiding{ false };  // false: the bike's collision is off while riding (it shoved the rider)
	bool  holdSeated{ true };  // build 83: while riding, Actor::Move holds her character controller as for anyone seated (read at start; 0 = moved as before)
	int   clockSource{ 0 };  // 0 = the game's frame time (smooth), 1 = wall clock (phase 3 build 3 and earlier)
	bool  blockFighting{ true };   // no attacking, blocking or drawing weapons while riding
	bool  blockPipboy{ true };     // build 12: the Pip-Boy can't be opened while riding (46: nor favorites, nor A on doors and things; 82: nor VATS; 105: the
	                               // Pip-Boy opens again, its light is off instead, the headlight has the hold); 0 = all of these left alone
	int   inputMode{ 0 };  // 0 = switch off the player's walk/jump/sneak input handlers, 1 = input enable layer (hides the HUD)

	// [Keys] Windows virtual-key codes (https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes)
	bool  activateToRide{ true };      // looking at the bike and pressing Activate gets on; holding it gets off
	float dismountHoldSec{ 0.6f };
	bool  holsterOnMount{ true };
	// [Headlight] (build 76)
	float headlightReach{ 1.0f };      // times the light records' reach (1024 units, about 15 m); applied when the light is made. To try longer ones
	// tyre dust (add-on particle nodes in the split mesh)
	// fusion core: the bike runs on one, like power armor (slot and core are in the split mesh)
	bool          coreEnabled{ true };
	std::uint32_t coreFormID{ 0x00075FE4 };      // AmmoFusionCore (Fallout4.esm)
	float         coreDrainIdlePctPerMin{ 0.5f };      // build 37: was 1
	float         coreDrainThrottlePctPerMin{ 2.5f };  // extra at full throttle
	float         coreDrainPctPerKm{ 2.5f };     // full throttle at the top speed (67 km/h): about 6 % a minute; since build 207 twice that (CoreDrain.h kNormal), so a core lasts ~9 min
	std::uint32_t coreInsertSound{ 0x00074537 };   // NPCHumanPowerArmorBatteryInsert
	std::uint32_t coreEmptySound{ 0x0007646F };    // UIPowerArmorBatteryLevelDepleted (no core / throttle with no power)
	std::uint32_t coreDepletedSound{ 0x00087E1F }; // UIPowerArmorBatteryWindDown (the core runs out)
	std::array<float, 3> coreRingModel{ 0.0f, -14.87f, 81.09f };  // the middle of the fuel cap's rim (bike model space, game units)
	std::array<float, 3> coreUpModel{ 0.0f, 0.223f, 0.975f };   // out of the hole (a little toward the rider)
	// [Wear] (build 55) what crashes and riding do to the parts (the numbers of a crash are in BikeWear.h)
	float crashDamage{ 1.0f };       // times that; 0 = crashes and landings do nothing
	float footDownTiltDeg{ 6.0f };   // build 160: how far the bike tips at a stop, her foot on the ground (Arli: "Build it at 6°"); 0 = off, both feet stay on the pegs
	bool  passenger{ true };         // build 158: her companion rides along behind her (read at start too: 0 = the game is left as it is)
	bool  companionsStayOut{ true }; // build 238: who travels with her stays out of every fight while she rides (StayOut.h); read at start too: 0 = the game is left as it is
	float hitDamage{ 1.0f };         // build 157: what riding into an enemy does to it, times this; 0 = she rides through everyone, as before
	float wheelsOldKm{ 75.0f };      // km of riding that wear a set of wheels out, 0 = they don't wear; since build 216 half as fast again, and more by spinning and sliding (TyreWear.h)
	float wheelsPreWarKm{ 150.0f };
	bool  dustEnabled{ true };
	float dustScale{ 1.0f };
	float dustMinKmh{ 8.0f };          // no dust below this
	float dustHardMinKmh{ 35.0f };     // on roads and other hard ground (not terrain): only a light puff above this
	float dustTrailMinKmh{ 15.0f };    // the lingering trail (dirt and grass only)
	float dustLandingSec{ 0.6f };      // a puff for this long after landing from a jump
	bool  dustClouds{ true };          // build 203: the big clouds beside the front tyre and a sliding rear tyre's dust (Dust.h); 0 = the dust as up to build 202
	float dustCloudMinKmh{ 20.0f };    // the clouds begin at this speed (loose ground only)
	float dustCloudSize{ 1.0f };       // how big, times that
	int keyReload{ 0x79 };    // F10
	// driving's second set of keys; the first is the game's own movement keys (build 152, GameKeys.h)
	int keyThrottle{ 0x26 };  // Up
	int keyBrake{ 0x28 };     // Down
	int keyLeft{ 0x25 };      // Left
	int keyRight{ 0x27 };     // Right
	int keyDebugHud{ 0x75 };  // F6, debug readout on/off
	int keySaveRecording{ 0x7A };  // F11, ride recorder: save the last seconds of riding to a file (F9 is the game's quickload)

	// [Recorder] (build 16) keeps every drawn frame of the last seconds of riding in memory; saves them on the key or
	// when a body point jumps relative to the bike. Diagnostic: reads only.
	bool  recEnabled{ true };
	float recKeySec{ 10.0f };     // seconds back the key saves
	bool  recAutoSave{ true };
	float recJumpUnits{ 6.0f };   // a body point moving more than this (units) relative to the bike in one frame
	float recBeforeSec{ 2.0f };   // automatic saves: seconds before and after the jump
	float recAfterSec{ 1.0f };
	int   recMaxAuto{ 5 };        // automatic saves per game session
	float recGapSec{ 10.0f };     // seconds between automatic saves

	// [Debug]
	int  renderMethod{ 0 };   // 0 = engine path (SetLocation/SetAngle + Update3DPosition) + node propagation, 1 = node transform only
	int  rayLayer{ -1 };          // collision layer for suspension rays; -1 = found out by itself
	bool useGamepad{ true };
	bool renderTranspose{ true };     // store the transposed rotation (engine matrices are row-vector style); 0 = old mirrored behaviour
	bool testTools{ false };          // build 159: the testing keys (F6, F10, F11), the ride recorder and the "Roadworthy plugin loaded" notice; off for players
	bool showHud{ false };            // debug readout (toggled by keyDebugHud)
	bool crashLog{ true };            // build 12c: write fatal-type exceptions and their call stack to the log

	static constexpr int kVersion = 9;  // older ini files are moved aside and rewritten with new defaults

	void        Load();
	void        LogValues() const;
	std::string Path() const;
};

Settings& GetSettings();
