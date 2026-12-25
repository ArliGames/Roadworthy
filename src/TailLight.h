#pragma once

// Build 188: the tail light (Arli's idea, 2026-12-24: "We could just have it switch on with the headlight ... and the faint red light on the road
// behind would be good, but just whatever happens naturally, no need to force it, we just put the light there and whatever it hits, it hits").
// The lamp on the rear fender, dead until then, shines whenever the headlight is lit, whatever its type, and brighter while she brakes (build 206:
// that also with the headlight off). Its glowing
// lens (two pieces, one of them shown) and the light's place are in the mesh (tools\nifsplit\add_taillight.py); the light is the game's own, a plain
// red cone without shadows, pointing straight back. Driver.cpp, UpdateTail. Nothing of it is in the save.
// Numbers only, no game headers: tools\simtest\taillight.cpp tests it.
namespace TailLight
{
	inline constexpr const char*   kNode = "MC_Taillight";
	inline constexpr const char*   kGlow[]{ "MC_TailGlow", "MC_BrakeGlow" };  // the lens, and while braking
	inline constexpr std::uint32_t kLight = 0x000D5F02;                      // DefaultRedSpot01NS: 90 degrees wide, reaches 256 units (3.7 m)
	inline constexpr float         kColour[]{ 1.0f, 0.10f, 0.05f };          // its own is a pale red (175, 80, 80)
	inline constexpr float         kBright[]{ 0.0f, 0.34f, 1.2f };           // how bright: dark, the tail light, the brake light (the record's own is 1; build 188 had 0.6 and 1.6, 188b 0.45 and 1.2, 206 0.24 and 1.2)

	// Build 206 (Arli): the brake light comes on with the headlight off too, and backing up as well, which is the same button; the tail light much less
	// bright, lens and light, so braking is plain to see with the lights on: a fifth, since build 208 a bit under a third (Arli: "pretty low, even at night"). As on real bikes, it only needs power.
	enum Shine : int
	{
		kDark,
		kTail,
		kBrake
	};

	constexpr Shine Wanted(bool a_power, bool a_headlight, bool a_pressed) { return !a_power ? kDark : a_pressed ? kBrake : a_headlight ? kTail : kDark; }

	// The brake pressed? A trigger let go rests near 0, not on it.
	struct Pressed
	{
		bool on{ false };

		bool Update(float a_brake) { return on = a_brake > (on ? 0.05f : 0.10f); }  // how far it's pressed (0 to 1)
	};
}
