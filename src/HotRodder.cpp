#include "HotRodder.h"

#include "Hooks.h"

namespace HotRodder
{
	namespace
	{
		using GetDescriptionFn = void (*)(RE::TESDescription*, RE::BSString&, const RE::TESForm*);
		GetDescriptionFn g_getDescription{ nullptr };

		// only called for the message of a "featured item" (a magazine, a bobblehead) in the viewer: a_this is always a BGSMessage's
		void TextHook(RE::TESDescription* a_this, RE::BSString& a_text, const RE::TESForm* a_form)
		{
			g_getDescription(a_this, a_text, a_form);
			const auto message = static_cast<const RE::BGSMessage*>(a_this);
			const std::string was{ a_text.c_str() ? a_text.c_str() : "" };
			const auto        now = TextFor(message->GetFormID(), was);
			if (now != was) {
				a_text.Set(now.c_str(), 0);
				static std::uint32_t told = 0;  // the log: once per issue
				if (std::exchange(told, message->GetFormID()) != message->GetFormID()) {
					REX::INFO("Hot Rodder: an issue's message ({:08X}) has the motorcycle in it: \"{}\"", message->GetFormID(), now.substr(now.rfind('\n') + 1));
				}
			}
		}
	}

	void Install()
	{
		const auto site = Hooks::Place(2223020, 0x2E0, 0x2A6);  // A617B0 (xref.py names the byte after the E8: tools\re\check_calls.py)
		auto&      tramp = REL::GetTrampoline();
		if (!Hooks::CallsTo(site, REL::ID(2193019).address()) || tramp.free_size() < 14) {
			REX::ERROR("Hot Rodder: the issues' messages stay the game's, its code for them is changed by something else or there is no room ({} bytes)", tramp.free_size());
			return;
		}
		g_getDescription = reinterpret_cast<GetDescriptionFn>(tramp.write_call<5>(site, reinterpret_cast<std::uintptr_t>(&TextHook)));
		REX::INFO("Hot Rodder: the issues' messages have the motorcycle in them (builds 214 and 215); trampoline room left {} bytes", tramp.free_size());
	}
}
