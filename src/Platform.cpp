// Compiled WITHOUT the precompiled header (see CMakeLists.txt).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <Xinput.h>

#include "Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Platform
{
	bool KeyDown(int a_vk)
	{
		return (::GetAsyncKeyState(a_vk) & 0x8000) != 0;
	}

	bool GameHasFocus()
	{
		const HWND fg = ::GetForegroundWindow();
		if (!fg) {
			return false;
		}
		DWORD pid = 0;
		::GetWindowThreadProcessId(fg, &pid);
		return pid == ::GetCurrentProcessId();
	}

	double NowSeconds()
	{
		static const double freq = [] {
			LARGE_INTEGER f{};
			::QueryPerformanceFrequency(&f);
			return static_cast<double>(f.QuadPart);
		}();
		LARGE_INTEGER c{};
		::QueryPerformanceCounter(&c);
		return static_cast<double>(c.QuadPart) / freq;
	}

	std::string PluginDirectory()
	{
		HMODULE self = nullptr;
		::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&PluginDirectory), &self);
		char buf[MAX_PATH]{};
		const DWORD len = ::GetModuleFileNameA(self, buf, MAX_PATH);
		std::string path(buf, len);
		const auto slash = path.find_last_of("\\/");
		return slash == std::string::npos ? std::string{} : path.substr(0, slash + 1);
	}

	void* ModuleAt(std::uintptr_t a_place)
	{
		HMODULE mod = nullptr;
		::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(a_place), &mod);
		return mod;
	}

	std::string FileNameOf(void* a_module)
	{
		char              buf[MAX_PATH]{};
		const DWORD       len = a_module ? ::GetModuleFileNameA(static_cast<HMODULE>(a_module), buf, MAX_PATH) : 0;
		const std::string path(buf, len);
		const auto        slash = path.find_last_of("\\/");
		return slash == std::string::npos ? path : path.substr(slash + 1);
	}

	bool IniHasKey(const std::string& a_file, const char* a_section, const char* a_key)
	{
		char buf[16]{};
		::GetPrivateProfileStringA(a_section, a_key, "\x01", buf, sizeof(buf), a_file.c_str());
		return !(buf[0] == '\x01' && buf[1] == '\0');
	}

	std::string IniRead(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_default)
	{
		std::vector<char> buf(256);
		::GetPrivateProfileStringA(a_section, a_key, a_default.c_str(), buf.data(), static_cast<DWORD>(buf.size()), a_file.c_str());
		return std::string(buf.data());
	}

	void IniWrite(const std::string& a_file, const char* a_section, const char* a_key, const std::string& a_value)
	{
		::WritePrivateProfileStringA(a_section, a_key, a_value.c_str(), a_file.c_str());
	}

	void IniRemove(const std::string& a_file, const char* a_section, const char* a_key)
	{
		::WritePrivateProfileStringA(a_section, a_key, nullptr, a_file.c_str());
	}

	namespace
	{
		using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

		// The game takes XInputGetState from XINPUT1_3.dll by its number, 2 (what Steam puts in its place, or a file of that name in the game's
		// folder, is then what we get too)
		GetState FromTheGamesFile()
		{
			static const GetState get = [] {
				const HMODULE file = ::GetModuleHandleW(L"XINPUT1_3.dll");
				const auto    f = file ? reinterpret_cast<GetState>(::GetProcAddress(file, MAKEINTRESOURCEA(2))) : nullptr;
				return f ? f : static_cast<GetState>(&::XInputGetState);
			}();
			return get;
		}
	}

	Pad ReadPad(int a_slot)
	{
		Pad          pad;
		XINPUT_STATE st{};
		if (a_slot < 0 || a_slot >= XUSER_MAX_COUNT || FromTheGamesFile()(static_cast<DWORD>(a_slot), &st) != ERROR_SUCCESS) {
			return pad;
		}
		pad.connected = true;
		float x = static_cast<float>(st.Gamepad.sThumbLX) / 32767.0f;
		constexpr float dz = static_cast<float>(XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) / 32767.0f;
		if (std::fabs(x) < dz) {
			x = 0.0f;
		} else {
			x = (x > 0.0f ? x - dz : x + dz) / (1.0f - dz);
		}
		pad.leftX = std::fmax(-1.0f, std::fmin(1.0f, x));
		auto trig = [](BYTE v) {
			return v < XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? 0.0f : static_cast<float>(v - XINPUT_GAMEPAD_TRIGGER_THRESHOLD) / (255.0f - XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
		};
		pad.leftTrigger = trig(st.Gamepad.bLeftTrigger);
		pad.rightTrigger = trig(st.Gamepad.bRightTrigger);
		pad.rawLeft = st.Gamepad.bLeftTrigger;
		pad.rawRight = st.Gamepad.bRightTrigger;
		pad.buttons = st.Gamepad.wButtons;
		return pad;
	}

	int CountPads()
	{
		int n = 0;
		for (int i = 0; i < XUSER_MAX_COUNT; ++i) {
			n += ReadPad(i).connected ? 1 : 0;
		}
		return n;
	}
}
