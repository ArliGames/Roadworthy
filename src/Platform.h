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

	// INI helpers (Win32 profile API). Read returns a_default when the key is missing.
	bool        IniHasKey(const std::string& a_file, const char* a_section, const char* a_key);
	std::string IniRead(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_default);
	void        IniWrite(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_value);

	struct Pad
	{
		bool  connected{ false };
		float leftX{ 0.0f };         // -1..1, deadzone applied
		float leftTrigger{ 0.0f };   // 0..1
		float rightTrigger{ 0.0f };  // 0..1
		bool  a{ false };            // A button (activate)
		bool  b{ false };            // B button (the Pip-Boy: held while riding, the headlight; build 76)
	};

	// first connected XInput controller
	Pad ReadPad();
}
