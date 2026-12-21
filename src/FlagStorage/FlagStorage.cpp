#include "FlagStorage.h"
#include <RE/Skyrim.h>
#include <mutex>

namespace RevertFlags {
	void FlagStorage::BackupFlags() {
		if (FlagStorage::IsInitialized.load()) [[unlikely]] return;
		const auto [formMap, mapLock] = RE::TESForm::GetAllForms();
		if (!formMap) [[unlikely]] return;
		// Initialize the internal storage
		{
			// BackupFlagMutex
			static std::mutex BackupFlagMutex;
			std::lock_guard<std::mutex> lock(BackupFlagMutex);
			// Double check lock (protected by BackupFlagMutex)
			if (FlagStorage::IsInitialized.load()) [[unlikely]] return;
			// BSReadLockGuard
			const RE::BSReadLockGuard guard{ mapLock.get() };
			for (const auto& [CurrentFormID, CurrentForm] : *formMap) {
				// Skip invalid form
				if (!CurrentForm || CurrentFormID == 0 ) [[unlikely]] continue;
				// Skip dynamic forms
				if (CurrentFormID >= 0xFF000000u) [[unlikely]] continue;
				// Get ObjectReference Pointer
				auto CurrentObjectReference = CurrentForm->AsReference();
				// Skip if not an ObjectReference
				if (!CurrentObjectReference) [[unlikely]] continue;
				// Skip Player and PlayerRef
				if (CurrentForm->IsPlayer() || CurrentForm->IsPlayerRef()) [[unlikely]] continue;
				// Retrieve the initial form flags and in-game flags
				const std::uint32_t formFlags = CurrentForm->GetFormFlags();
				const std::uint16_t inGameFlags = CurrentForm->inGameFormFlags.underlying();
				// Store the flags in the internal storage
				FlagStorage::InternalStorage.emplace(CurrentFormID, FlagStorageEntry{ formFlags, inGameFlags });
			}
			FlagStorage::IsInitialized.store(true);
		}
	}

	auto FlagStorage::IsFlagStorageInitialized() -> bool {
		return FlagStorage::IsInitialized.load();
	}

	auto FlagStorage::GetFlagStorageEntry(std::uint32_t formID) -> std::optional<FlagStorageEntry> {
		const auto it = FlagStorage::InternalStorage.find(formID);
		if (it != FlagStorage::InternalStorage.end()) [[likely]] return it->second;
		else [[unlikely]] return std::nullopt;
	}
}