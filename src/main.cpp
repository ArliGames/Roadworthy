// Motorcycle F4SE plugin: the vanilla dirty motorcycle made rideable.
#include "Driver.h"
#include "Settings.h"

// Logs to Documents\My Games\Fallout4\F4SE\Roadworthy.log. With [Debug] TestTools = 1 it also says so on the HUD
// once a game is loaded or a new game starts.

namespace
{
	void OnF4SEMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}

		switch (a_msg->type) {
		case F4SE::MessagingInterface::kPostLoadGame:
		case F4SE::MessagingInterface::kNewGame:
			{
				const bool isNewGame = a_msg->type == F4SE::MessagingInterface::kNewGame;
				REX::INFO("game ready ({})", isNewGame ? "new game" : "post load game");
				if (GetSettings().testTools) {  // build 159
					RE::SendHUDMessage::ShowHUDMessage("Roadworthy plugin loaded", nullptr, false, false);
				}
				if (isNewGame) {
					Driver::OnNewGame();
				} else {
					Driver::OnPostLoadGame();
				}
			}
			break;
		case F4SE::MessagingInterface::kPreLoadGame:
			Driver::OnPreLoadGame();
			break;
		case F4SE::MessagingInterface::kPreSaveGame:
			Driver::OnPreSaveGame();
			break;
		case F4SE::MessagingInterface::kGameDataReady:
			REX::INFO("game data ready");
			Driver::OnDataReady();
			break;
		default:
			break;
		}
	}
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se, { .trampoline = true, .trampolineSize = 256 });  // build 184 (was 192): two more for the saddlebags' weight limit; build 79: three call hooks for riding in first person; builds 83, 90, 92, 99 and 158: one more each; build 170: three; builds 172 and 178: one more each (14 bytes each)

	REX::INFO("Roadworthy plugin loaded, runtime {}", a_f4se->RuntimeVersion().string());

	Driver::Install();

	if (const auto messaging = F4SE::GetMessagingInterface()) {
		if (!messaging->RegisterListener(OnF4SEMessage)) {
			REX::ERROR("failed to register F4SE messaging listener");
		}
	} else {
		REX::ERROR("F4SE messaging interface unavailable");
	}

	return true;
}
