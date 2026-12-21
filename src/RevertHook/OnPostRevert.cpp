#include "RevertHook.h"

#include "FlagRevert/FlagRevert.h"
#include "FlagStorage/FlagStorage.h"

#include <RE/Skyrim.h>

#include <cstdint>

namespace RevertFlags
{
	void RevertHook::OnPostRevert(RE::TESObjectREFR* a_this, RE::BGSLoadFormBuffer* a_buf)
	{
		// Skip if either pointer is null
		if (!a_this || !a_buf) [[unlikely]] return;
		// Skip if the flag storage has not been initialized.
		if (!FlagStorage::IsFlagStorageInitialized()) [[unlikely]] return;
		
		// Skip forms that the load manager marks as skipped, pending, or dynamically constructed.
		static constexpr std::uint32_t kBlockingControlMask =
			static_cast<std::uint32_t>(RE::BGSLoadFormData::Flags::kSkipForm) |
			static_cast<std::uint32_t>(RE::BGSLoadFormData::Flags::kFormPending) |
			static_cast<std::uint32_t>(RE::BGSLoadFormData::Flags::kConstructedForm);
		if ((a_buf->flags.underlying() & kBlockingControlMask) != 0) [[unlikely]] {
			return;
		}

		// Only revert when oldChangeFlags contains kFlags and the target save omits kFlags.
		static constexpr std::uint32_t kChangeFlagKFlags = RE::TESForm::ChangeFlags::kFlags;
		if ((a_buf->oldChangeFlags & kChangeFlagKFlags) == 0 ||
		    (a_buf->changeFlags & kChangeFlagKFlags) != 0) [[likely]] {
			return;
		}

		// Query the FlagStorage for backup value
		const auto FlagQuery = FlagStorage::GetFlagStorageEntry(a_this->GetFormID());
		if (!FlagQuery) [[unlikely]] return;

		const auto result = FlagRevert(a_this, FlagQuery->initialFormFlags, FlagQuery->initialInGameFlags);
		switch(result) {
			case RevertResult::INVALID_REFERENCE: {
				RevertHook::InvalidRefCount.fetch_add(1, std::memory_order_relaxed);
				break;
			}
			case RevertResult::NOT_CHANGED: {
				RevertHook::NotChangedCount.fetch_add(1, std::memory_order_relaxed);
				break;
			}
			case RevertResult::FULLY_REVERTED: {
				RevertHook::FullyRevertedCount.fetch_add(1, std::memory_order_relaxed);
				break;
			}
			case RevertResult::FLAG_NOT_IMPLEMENTED: {
				RevertHook::FlagNotImplementedCount.fetch_add(1, std::memory_order_relaxed);
				break;
			}
		}
		return;
	}
}
