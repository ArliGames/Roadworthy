#pragma once

// Thin wrappers around Win32 / XInput, compiled in Platform.cpp without the
// CommonLibF4 precompiled header so <Windows.h> never meets RE/ headers.

#include <cstdint>
#include <string>

namespace Platform
{
	// true while the key is held (GetAsyncKeyState high bit)
	bool KeyDown(int a_vk);

	// true when the game window is the foreground window
	bool GameHasFocus();

	// monotonic seconds (QueryPerformanceCounter)
	double NowSeconds();

	// directory that contains this DLL, with trailing separator
	std::string PluginDirectory();

	// build 248: the loaded program or DLL an address is in, or nullptr, and its file's name without the folder (empty for none)
	void*       ModuleAt(std::uintptr_t a_place);
	std::string FileNameOf(void* a_module);

	// INI helpers (Win32 profile API). Read returns a_default when the key is missing.
	bool        IniHasKey(const std::string& a_file, const char* a_section, const char* a_key);
	std::string IniRead(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_default);
	void        IniWrite(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_value);
	void        IniRemove(const std::string& a_file, const char* a_section, const char* a_key);

	struct Pad
	{
		bool  connected{ false };
		float leftX{ 0.0f };         // -1..1, deadzone applied
		float leftTrigger{ 0.0f };   // 0..1
		float rightTrigger{ 0.0f };  // 0..1
		std::uint16_t buttons{ 0 };  // XInput's, a bit each (GameKeys::PadDown says which is which; up to build 190 A and B)
		std::uint8_t  rawLeft{ 0 }, rawRight{ 0 };  // the triggers as they come, 0..255 (for the log)
	};

	// The controller in this slot (0 to 3; < 0 = none), asked of the XInput file the game itself has loaded. Build 191: up to 190 it was the first
	// one connected, looked for anew each time and in another file (xinput1_4), which need not be the one the game plays with.
	Pad ReadPad(int a_slot);

	// how many controllers are connected, whichever the game uses (for the log)
	int CountPads();
}
