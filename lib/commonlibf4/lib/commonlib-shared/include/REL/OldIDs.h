#pragma once

// Made by tools/re/old/make_table.py, not by hand. The game's functions and data that this mod uses, by their numbers in the Address Library:
// now = since the update of 2024 (1.10.980 and later), then = before it (1.10.163).
// "template": from LucaDotGit/CommonLibF4 (GPL-3.0). "compared": looked up for this mod by comparing the two versions.

#include <cstdint>

namespace REL::OldIDs
{
	struct Pair
	{
		std::uint64_t now;
		std::uint64_t then;
	};

	inline constexpr std::uint64_t kFirstNew = 2000000;

	inline constexpr Pair kTable[]{
		{ 2188681, 967277 },  // BSPointerHandle::BSPointerHandleManagerInterface::GetSmartPointer, template
		{ 2189587, 405390 },  // ActorValue::Singleton, template
		{ 2190088, 1329859 },  // ExtraDataList::Ctor, compared
		{ 2190124, 1208294 },  // ExtraDataList::SetHealthPerc, compared
		{ 2190226, 196530 },  // ExtraDataList::GetHealthPerc, compared
		{ 2190241, 859728 },  // Quest.cpp:185, compared
		{ 2192077, 96906 },  // Driver.cpp:1091, compared
		{ 2192245, 1425657 },  // BSSpinLock::lock, compared
		{ 2192301, 500304 },  // TESDataHandler::CreateReferenceAtLocation, template
		{ 2193019, 523613 },  // TESDescription::GetDescription, template
		{ 2193773, 378389 },  // a bullet hole taken off the list, compared
		{ 2193819, 1300345 },  // BGSDynamicPersistenceManager::PromoteReference, template
		{ 2193820, 222813 },  // BGSDynamicPersistenceManager::DemoteReference, template
		{ 2193874, 1001125 },  // the list of copies of a cloning process emptied (TableTop.cpp), compared
		{ 2193875, 1519805 },  // the list of what is done of a cloning process emptied (TableTop.cpp), compared
		{ 2194009, 1200959 },  // BGSInventoryInterface::RequestInventoryItem, template
		{ 2194566, 1330136 },  // GridCellArray::Get, compared
		{ 2194790, 433996 },  // a texture let go, compared
		{ 2194796, 820921 },  // Driver.cpp:12840, compared
		{ 2194797, 1073050 },  // Driver.cpp:12841, compared
		{ 2194803, 499745 },  // Driver.cpp:12831, compared
		{ 2194804, 845361 },  // Driver.cpp:12822, compared
		{ 2194806, 126855 },  // Driver.cpp:12842, compared
		{ 2194809, 1415367 },  // Driver.cpp:12821, compared
		{ 2194970, 905705 },  // Workshop::FindNearestValidWorkshop, template
		{ 2195029, 190731 },  // Junk.cpp:65, compared
		{ 2195187, 330943 },  // Junk.cpp:64, compared
		{ 2195747, 1379897 },  // hkReferencedObject::RemoveReference, template
		{ 2197338, 729834 },  // Junk.cpp:101, compared
		{ 2197563, 1095748 },  // BGSObjectInstance::ctor, template
		{ 2198054, 37704 },  // TESFurniture::Activate, compared
		{ 2198256, 30546 },  // Driver.cpp:7879, compared
		{ 2198386, 162960 },  // Quest.cpp:579, compared
		{ 2198697, 1397471 },  // Driver.cpp:3110, compared
		{ 2198702, 797145 },  // , compared
		{ 2199627, 1342993 },  // Junk.cpp:66, compared
		{ 2200260, 1326073 },  // TESObjectCELL::GetbhkWorld, compared
		{ 2200263, 434717 },  // TESObjectCELL::Pick, compared
		{ 2200268, 486913 },  // Driver.cpp:1233, compared
		{ 2200892, 911188 },  // Driver.cpp:7389, compared
		{ 2200939, 333415 },  // TESObjectREFR::GetInventoryObjectCount, template
		{ 2200952, 1042757 },  // Junk.cpp:67, compared
		{ 2201001, 1377567 },  // TESObjectREFR::GetWeightInContainer, template
		{ 2201082, 766937 },  // TESObjectREFR::FindReferenceFor3D, template
		{ 2201126, 1212056 },  // TESObjectREFR::GetDisplayFullName, compared
		{ 2201134, 1049748 },  // TESObjectREFR::SetAngleOnReference, template
		{ 2201138, 1101832 },  // TESObjectREFR::SetLocationOnReference, template
		{ 2201146, 407609 },  // Junk.cpp:63, compared
		{ 2201147, 753531 },  // TESObjectREFR::ActivateRef, template
		{ 2201149, 629658 },  // TESObjectREFR::MoveRefToNewSpace, template
		{ 2201163, 1135470 },  // TESObjectREFR::GetCurrentLocation, template
		{ 2201167, 576133 },  // MapMarker.cpp:40, compared
		{ 2201196, 1573130 },  // TESObjectREFR::GetHandle, compared
		{ 2201199, 761346 },  // TESObjectREFR::SetWantsDelete, template
		{ 2201819, 166230 },  // TESActivateEvent::GetEventSource, template
		{ 2201884, 548625 },  // TerminalMenuItemRunEvent::GetEventSource, template
		{ 2201886, 1411899 },  // TESHitEvent::GetEventSource, template
		{ 2202880, 896772 },  // TESWorldSpace::AdjustMapMarkerCoord, compared
		{ 2202924, 903020 },  // TESWorldSpace::GetSkyCell, compared
		{ 2203310, 542530 },  // Driver.cpp:1092, compared
		{ 2203699, 287580 },  // Driver.cpp:8746, compared
		{ 2206662, 140278 },  // Quest.cpp:139, compared
		{ 2207655, 1173627 },  // Actor::IsSneaking, template
		{ 2207719, 295135 },  // Quest.cpp:131, compared
		{ 2207727, 1276838 },  // Quest.cpp:212, compared
		{ 2207733, 690102 },  // TESQuest::GetActive, compared
		{ 2207734, 1567562 },  // Quest.cpp:151, compared
		{ 2207742, 966433 },  // Quest.cpp:123, compared
		{ 2207743, 952799 },  // TESQuest::SetStage, template
		{ 2207744, 845755 },  // TESQuest: is a stage done, compared
		{ 2207791, 448234 },  // an alias filled (Engine.cpp), compared
		{ 2207810, 688914 },  // TESQuest::GetAliasedRef, compared
		{ 2212059, 1075623 },  // BSTempEffectDebris::ctor, template
		{ 2212102, 1439678 },  // Driver.cpp:6766, compared
		{ 2214660, 119836 },  // Driver.cpp:10310, compared
		{ 2214742, 858847 },  // PlayerCamera::SetState, template
		{ 2214960, 392016 },  // MapMarker.cpp:47, compared
		{ 2219437, 1176757 },  // PowerArmor::ActorInPowerArmor, template
		{ 2219550, 725908 },  // the crosshair's result is stored, compared
		{ 2219554, 795749 },  // what the crosshair takes, compared
		{ 2220247, 481248 },  // Driver.cpp:11478, compared
		{ 2222143, 839690 },  // the HUD: does this one take orders ("Command"), compared
		{ 2222440, 1163005 },  // SendHUDMessage::ShowHUDMessage, template
		{ 2222443, 1321764 },  // SendHUDMessage::PushHUDMode, template
		{ 2222444, 1495042 },  // SendHUDMessage::PopHUDMode, template
		{ 2222835, 279934 },  // Saddlebags.cpp:217, compared
		{ 2222836, 1343798 },  // Saddlebags.cpp:66, compared
		{ 2222840, 1099497 },  // , compared
		{ 2222851, 679538 },  // , compared
		{ 2223020, 299133 },  // , compared
		{ 2223200, 863029 },  // GameMenuBase::CacheShaderFXQuadsForRenderer_Impl, template
		{ 2223201, 65166 },  // GameMenuBase::TransferCachedShaderFXQuadsForRenderer, template
		{ 2223202, 1554334 },  // GameMenuBase::SetViewportRect, template
		{ 2223203, 583584 },  // GameMenuBase::AppendShaderFXInfos, template
		{ 2223204, 1367353 },  // GameMenuBase::SetIsTopButtonBar, template
		{ 2223205, 1274450 },  // GameMenuBase::OnMenuDisplayStateChanged, template
		{ 2224074, 92696 },  // PipboyMapMenu::UpdateData, compared
		{ 2224185, 640967 },  // MapMarker.cpp:524, compared
		{ 2227538, 790315 },  // Driver.cpp:10419, compared
		{ 2228200, 1527703 },  // BGSNumericIDIndex::SetNumericID, template
		{ 2228917, 633524 },  // Main: one frame of the game, compared
		{ 2228974, 378257 },  // , compared
		{ 2229241, 60360 },  // Driver.cpp:6785, compared
		{ 2229242, 312656 },  // Driver.cpp:6776, compared
		{ 2229245, 1335186 },  // Driver.cpp:3213,Driver.cpp:10085, compared
		{ 2229317, 112638 },  // the game's queue: this one uses or wears an item (step 0x85), compared
		{ 2229625, 353571 },  // Actor::SetHeading, template
		{ 2229853, 61215 },  // Driver.cpp:1275, compared
		{ 2229934, 737625 },  // Actor::Move, template
		{ 2229968, 1148686 },  // Actor::GetHostileToActor, template
		{ 2230125, 1368313 },  // Actor::GetPerkRank, template
		{ 2230148, 46113 },  // Driver.cpp:10344, compared
		{ 2230668, 526783 },  // bhkPickData::ctor, template
		{ 2230963, 1147162 },  // Driver.cpp:3186,Driver.cpp:10021, compared
		{ 2231078, 765218 },  // , compared
		{ 2231081, 696609 },  // Driver.cpp:8415, compared
		{ 2231111, 103180 },  // Driver.cpp:7431, compared
		{ 2231392, 988029 },  // ActorEquipManager::EquipObject, template
		{ 2231704, 1446774 },  // AIProcess::SetupSpecialIdle, template
		{ 2231705, 434460 },  // AIProcess::StopCurrentIdle, template
		{ 2231738, 1376336 },  // AIProcess::SetActorsDetectionEvent, template
		{ 2231928, 762942 },  // Driver.cpp:10159, compared
		{ 2232232, 1234355 },  // , compared
		{ 2232240, 198921 },  // Driver.cpp:10160, compared
		{ 2232384, 533106 },  // AIProcess::KnockExplosion, template
		{ 2233006, 978934 },  // the player's foot placement on the ground, asked for, compared
		{ 2233039, 785533 },  // the activate button activates what the crosshair has, compared
		{ 2233056, 922962 },  // PlayerCharacter::GetDifficultyLevel, template
		{ 2233281, 1197830 },  // , compared
		{ 2233292, 1512872 },  // PlayerCharacter::ScopedInventoryChangeMessageContext::ctor, compared
		{ 2233293, 542100 },  // PlayerCharacter::ScopedInventoryChangeMessageContext::dtor, compared
		{ 2233324, 259699 },  // Driver.cpp:3249, compared
		{ 2234200, 535744 },  // whether an actor is updated in the next frame, compared
		{ 2234226, 1035467 },  // the question before it, compared
		{ 2234796, 818081 },  // PlayerControls::DoAction, template
		{ 2236494, 523608 },  // the foot placement on the ground, compared
		{ 2236622, 747470 },  // bhkPickData::SetStartEnd, template
		{ 2236658, 1270292 },  // Explosion::GetDamage, template
		{ 2236667, 456775 },  // Gunfire.cpp:118, compared
		{ 2236839, 335592 },  // Driver.cpp:7427, compared
		{ 2236841, 1292566 },  // Driver.cpp:7428, compared
		{ 2236862, 879813 },  // Driver.cpp:7429, compared
		{ 2236865, 684660 },  // Driver.cpp:7430, compared
		{ 2236994, 308923 },  // Gunfire.cpp:51, compared
		{ 2236995, 627172 },  // Gunfire.cpp:50, compared
		{ 2248260, 1392051 },  // , compared
		{ 2248271, 533372 },  // Driver.cpp:9454, compared
		{ 2248355, 1184850 },  // Driver.cpp:9456, compared
		{ 2248393, 202079 },  // , compared
		{ 2248398, 1021253 },  // Driver.cpp:9487, compared
		{ 2248399, 50495 },  // Driver.cpp:9502, compared
		{ 2248414, 535441 },  // Driver.cpp:9455, compared
		{ 2248421, 839543 },  // PlayerCamera::QCameraEquals, compared
		{ 2248608, 1105206 },  // Saddlebags.cpp:275, compared
		{ 2248805, 485511 },  // Tips.cpp:62, compared
		{ 2248806, 537710 },  // Tips.cpp:72, compared
		{ 2249707, 1227993 },  // UIUtils::PlayMenuSound, template
		{ 2251666, 32643 },  // what the script function Actor.StopCombat does, compared
		{ 2253320, 8145 },  // Junk.cpp:38, compared
		{ 2253997, 1295680 },  // Quest.cpp:176, compared
		{ 2254251, 1332434 },  // Driver.cpp:2294,Quest.cpp:159, compared
		{ 2254289, 387719 },  // Quest.cpp:194, compared
		{ 2267042, 384073 },  // BSSoundHandle::Play, template
		{ 2267045, 1340948 },  // BSSoundHandle::Stop, template
		{ 2267046, 1514207 },  // BSSoundHandle::IsPlaying, compared
		{ 2267048, 1154607 },  // BSSoundHandle::IsValid, compared
		{ 2267059, 940583 },  // BSSoundHandle::SetFrequency, compared
		{ 2267060, 1552262 },  // BSSoundHandle::SetFrequencyVariance, compared
		{ 2267061, 581557 },  // BSSoundHandle::SetStaticAttenuation, template
		{ 2267066, 1179144 },  // BSSoundHandle::SetObjectToFollow, compared
		{ 2267067, 208569 },  // BSSoundHandle::ClearFollowedObject, template
		{ 2267071, 21409 },  // ModifyMenu.cpp:141, compared
		{ 2267076, 260328 },  // BSSoundHandle::FadeOutAndRelease, template
		{ 2267105, 1419045 },  // BSAudioManager::GetSoundHandle, template
		{ 2267872, 652767 },  // MemoryManager::Allocate, template
		{ 2267874, 1582181 },  // MemoryManager::Deallocate, template
		{ 2267897, 1573164 },  // BSReadWriteLock::lock_read, compared
		{ 2267984, 923307 },  // ScrapHeap::Deallocate, template
		{ 2268244, 537494 },  // BSInputEnableManager::AllocateNewLayer, template
		{ 2268248, 243830 },  // Driver.cpp:9378, compared
		{ 2268249, 1027893 },  // Driver.cpp:10381, compared
		{ 2268263, 1432984 },  // BSInputEnableManager::EnableUserEvent, template
		{ 2268265, 1419268 },  // BSInputEnableManager::EnableOtherEvent, template
		{ 2268272, 659989 },  // BSInputEnableLayer::DecRef, template
		{ 2268318, 1419480 },  // Driver.cpp:8530, compared
		{ 2268335, 1404410 },  // ControlMap::PushInputContext, template
		{ 2268336, 74587 },  // ControlMap::PopInputContext, template
		{ 2268720, 1204430 },  // BSStringPool::Entry::Release, template
		{ 2268729, 507142 },  // BSStringPool::GetEntry_char, template
		{ 2269855, 418201 },  // NiObject::CreateClone (TableTop.cpp), compared
		{ 2274874, 721878 },  // Driver.cpp:8774, compared
		{ 2274963, 1007580 },  // Driver.cpp:8744, compared
		{ 2275153, 1066398 },  // BSModelDB::Demand01, template
		{ 2277762, 1223055 },  // bhkPickData::GetBody, template
		{ 2277770, 1181584 },  // bhkPickData::HasHit, template
		{ 2277771, 476687 },  // bhkPickData::GetHitFraction, template
		{ 2277913, 200912 },  // bhkNPCollisionObject::SetMotionType, template
		{ 2277926, 1127049 },  // bhkNPCollisionObject::GetBody, template
		{ 2278083, 1349330 },  // Driver.cpp:1090, compared
		{ 2278085, 962716 },  // bhkUtilFunctions::GetAVObjectFromBodyID, template
		{ 2278292, 930529 },  // Driver.cpp:1360, compared
		{ 2284766, 1519575 },  // UI::RegisterMenu, compared
		{ 2284772, 1436639 },  // UI::RefreshCursor, template
		{ 2284929, 1182019 },  // UIMessageQueue::AddMessage, compared
		{ 2285791, 254218 },  // GFx::Value::GetArraySize, template
		{ 2285881, 827659 },  // GFx::Value::GetElement, template
		{ 2286078, 788691 },  // GFx::Value::HasMember, template
		{ 2286101, 655847 },  // GFx::Value::Invoke, template
		{ 2286228, 244786 },  // GFx::Value::ObjectAddRef, template
		{ 2286229, 856221 },  // GFx::Value::ObjectRelease, template
		{ 2286424, 1330475 },  // GFx::Value::PushBack, template
		{ 2286589, 1360149 },  // GFx::Value::SetMember, template
		{ 2287021, 544646 },  // BSGFxShaderFXTarget::AppendShaderFXInfos, template
		{ 2287022, 278402 },  // BSGFxShaderFXTarget::EnableShadedBackground, template
		{ 2287027, 876001 },  // BSGFxShaderFXTarget::CreateAndSetFiltersToHUD, template
		{ 2287033, 848563 },  // BSGFxShaderFXTarget::ProcessEvent, template
		{ 2287230, 404814 },  // GFx::Movie::Release, template
		{ 2287327, 1229383 },  // BSGFxDisplayObject::RemoveChild, template
		{ 2287374, 1071829 },  // IMenu::RefreshPlatform, template
		{ 2287379, 937304 },  // IMenu::PassesRenderConditionText, template
		{ 2287392, 1241790 },  // IMenu::ShouldHandleEvent, template
		{ 2287395, 150211 },  // IMenu::ProcessScaleformEvent, template
		{ 2287422, 1526234 },  // BSScaleformManager::LoadMovieImpl, template
		{ 2287494, 119731 },  // MapMarker.cpp:551, compared
		{ 2316270, 1016072 },  // Driver.cpp:8710, compared
		{ 2316284, 1065016 },  // a property's passes cleared (Decks.cpp, TableTop.cpp), compared
		{ 2316334, 60728 },  // Driver.cpp:8743, compared
		{ 2316352, 108626 },  // Driver.cpp:8745, compared
		{ 2316549, 1375091 },  // MapMarker.cpp:541, compared
		{ 2317464, 1410391 },  // Driver.cpp:7896, compared
		{ 2661402, 226372 },  // TESFullName::SparseFullNameMap, compared
		{ 2661449, 1364497 },  // the end mark of a cloning process (TableTop.cpp), compared
		{ 2661450, 463710 },  // the end mark of a cloning process (TableTop.cpp), compared
		{ 2664493, 1574543 },  // Driver.cpp:9314, compared
		{ 2664588, 1459036 },  // Driver.cpp:9112, compared
		{ 2665146, 13322 },  // Driver.cpp:8546, compared
		{ 2665164, 721264 },  // bShowTutorials:Interface, compared
		{ 2665426, 409811 },  // hkContainerHeapAllocator::Allocator, template
		{ 2666440, 1412389 },  // the letter behind the names of copies (TableTop.cpp), compared
		{ 2666498, 1250750 },  // Driver.cpp:6456, compared
		{ 2666592, 519045 },  // Driver.cpp:12420, compared
		{ 2698044, 1194835 },  // TES::Singleton, template
		{ 2698072, 522947 },  // PlayerCharacter::GetPlayerHandle, template
		{ 2698331, 7491 },  // TaskQueueInterface::Singleton, template
		{ 2701328, 790600 },  // Driver.cpp:9300, compared
		{ 2703058, 1321158 },  // BSAudioManager::Singleton, template
		{ 2703179, 1256126 },  // BSTimer::Singleton, template
		{ 2703181, 112550 },  // Driver.cpp:9315, compared
		{ 2703182, 1013228 },  // Driver.cpp:9316, compared
		{ 2703234, 767844 },  // INIPrefSettingCollection::Singleton, template
		{ 2703475, 895701 },  // how copies are made (TableTop.cpp), compared
		{ 2703527, 50201 },  // Driver.cpp:6457, compared
		{ 2703992, 32486 },  // , compared
		{ 2704108, 791183 },  // INISettingCollection::Singleton, template
		{ 2704621, 600795 },  // BSGraphics::State::Singleton, template
		{ 2704798, 933986 },  // , compared
		{ 2707105, 578487 },  // UI::MenuMapLock, template
		{ 2707340, 421543 },  // ApplyColorUpdateEvent::GetEventSource, template
		{ 2707353, 939898 },  // Memory::Heap, template
		{ 2712479, 1327069 },  // Driver.cpp:7897, compared
		{ 4471522, 343176 },  // MemoryManager::Singleton, template
		{ 4471693, 407804 },  // BSStringT::Set, compared
		{ 4494126, 1517430 },  // GFx::Value::GetMember, template
		{ 4796065, 1171980 },  // PlayerCamera::Singleton, template
		{ 4796078, 1424022 },  // BSTEvent::BSTGlobalEvent::Singleton, template
		{ 4796135, 711558 },  // TESDataHandler::Singleton, template
		{ 4796160, 1569706 },  // ProcessLists::Singleton, template
		{ 4796297, 781703 },  // BSInputEnableManager::Singleton, template
		{ 4796312, 109630 },  // BGSDynamicPersistenceManager::Singleton, template
		{ 4796314, 548587 },  // UI::Singleton, template
		{ 4796372, 1178971 },  // PipboyDataManager::Singleton, template
		{ 4796377, 82123 },  // UIMessageQueue::Singleton, template
		{ 4796378, 1444952 },  // Calendar::Singleton, template
		{ 4796420, 996227 },  // GameScript::GameVM::Singleton, template
		{ 4796465, 422985 },  // TESForm::FormNumericIDMap, template
		{ 4796476, 691815 },  // TESForm::FormNumericIDMapLock, template
		{ 4796548, 1248211 },  // the bullet holes' lock, compared
		{ 4796551, 716374 },  // BGSDecalManager::Singleton, template
		{ 4796586, 501899 },  // BGSInventoryInterface::Singleton, template
		{ 4796889, 106578 },  // BSScaleformManager::Singleton, template
		{ 4798212, 303410 },  // PlayerCharacter::Singleton, template
		{ 4798287, 1174340 },  // ActorEquipManager::Singleton, template
		{ 4799277, 1435712 },  // Tips.cpp:36, compared
		{ 4799306, 544871 },  // PlayerControls::Singleton, template
		{ 4799307, 325206 },  // ControlMap::Singleton, template
		{ 4803374, 186439 },  // ModifyMenu.cpp:493, compared
		{ 4807767, 1284221 },  // BSInputDeviceManager::Singleton, template
	};
}
