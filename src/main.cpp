#include "FlagStorage/FlagStorage.h"
#include "RevertHook/RevertHook.h"
#include "FailureHandle/ExitGame.h"
namespace
{
	void SKSEMessageHandler(SKSE::MessagingInterface::Message* a_message)
	{
		if (!a_message) [[unlikely]] return;

		switch (a_message->type) {
		case SKSE::MessagingInterface::kDataLoaded: {
			RevertFlags::FlagStorage::BackupFlags();
			const auto HookInstallResult = RevertFlags::RevertHook::Install();
			if (!HookInstallResult) [[unlikely]] {
				SKSE::log::error("RevertFlags MOD Failed to install the hook:\n{}", HookInstallResult.error());
			}
			break;
		}
		case SKSE::MessagingInterface::kNewGame:
		case SKSE::MessagingInterface::kPostLoadGame:
			if (!RevertFlags::FlagStorage::IsFlagStorageInitialized()) [[unlikely]] {
				RevertFlags::ShowExitGameMessageBox("RevertFlags MOD: Fatal Failure\nFlag storage was not initialized.\nThis is a fatal error, the game will now exit.\nPlease check your game version, and update RevertFlags.");
				return;
			}
			RevertFlags::RevertHook::ReportRevertHookStats();
			RevertFlags::RevertHook::ResetRevertHookStats();
			break;
		default:
			break;
		}
	}
}

extern "C" DLLEXPORT bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse) {
    SKSE::Init(a_skse);
    auto MessagingInterfacePtr = reinterpret_cast<SKSE::MessagingInterface*>(a_skse->QueryInterface(SKSE::LoadInterface::kMessaging));
    if (!MessagingInterfacePtr) {
        SKSE::log::critical("RevertFlags MOD: Failed to load messaging interface! This error is fatal, plugin will not load.");
        return false;
    }
    auto RegisterResult = MessagingInterfacePtr->RegisterListener("SKSE", SKSEMessageHandler);
    if (!RegisterResult) {
        SKSE::log::critical("RevertFlags MOD: Failed to register SKSE messaging listener! This error is fatal, plugin will not load.");
        return false;
    }
    return true;
}
