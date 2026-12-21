#include "FlagRevert.h"

#include <RE/Skyrim.h>

namespace RevertFlags
{
	RevertResult FlagRevert(RE::TESObjectREFR* TargetRef, const std::uint32_t FormFlags, const std::uint16_t InGameFlags)
	{
		static constexpr std::uint32_t FormFlagMask {
			// RE::TESObjectREFR::RecordFlags::kDeleted | // Bit 5 (0x000020): kDeleted
			// RE::TESObjectREFR::RecordFlags::kHiddenFromLocalMap | // Bit 6 (0x000040) (TESForm::RecordFlags::kKnown)
			RE::TESObjectREFR::RecordFlags::kInitiallyDisabled | // Bit 11 (0x000800) (TESForm::RecordFlags::kDisabled)
			// RE::TESObjectREFR::RecordFlags::kHarvested| // Bit 13 (0x002000): kHarvested (also kEmpty / kResetDestruction / kStartUnconscious / kSkyMarker)
			// RE::TESObjectREFR::RecordFlags::kIsFullLOD| // Bit 16 (0x010000): kIsFullLOD (also kNeverFades / TESForm::RecordFlags::kRandomAnim)			
			// RE::TESObjectREFR::RecordFlags::kIgnoreFriendlyHits| // Bit 20 (0x100000): kIgnoreFriendlyHits
			// RE::TESForm::RecordFlags::kDestroyed| // Bit 23 (0x800000): kDestroyed (defined on TESForm::RecordFlags)
			0
		};
		static constexpr std::uint32_t FormFlagFinalMask {
			RE::TESObjectREFR::RecordFlags::kDeleted | // Bit 5 (0x000020): kDeleted
			RE::TESObjectREFR::RecordFlags::kHiddenFromLocalMap | // Bit 6 (0x000040) (TESForm::RecordFlags::kKnown)
			RE::TESObjectREFR::RecordFlags::kInitiallyDisabled | // Bit 11 (0x000800) (TESForm::RecordFlags::kDisabled)
			RE::TESObjectREFR::RecordFlags::kHarvested| // Bit 13 (0x002000): kHarvested (also kEmpty / kResetDestruction / kStartUnconscious / kSkyMarker)
			RE::TESObjectREFR::RecordFlags::kIsFullLOD| // Bit 16 (0x010000): kIsFullLOD (also kNeverFades / TESForm::RecordFlags::kRandomAnim)			
			RE::TESObjectREFR::RecordFlags::kIgnoreFriendlyHits| // Bit 20 (0x100000): kIgnoreFriendlyHits
			RE::TESForm::RecordFlags::kDestroyed| // Bit 23 (0x800000): kDestroyed (defined on TESForm::RecordFlags)
			0
			// The rest of the bits are not even restored in LoadGame().
		};
		static_assert(FormFlagFinalMask == 0x912860u); // The final mask should match the expected value based on the defined flags.

		static constexpr std::uint16_t InGameFlagMask = {
			// static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kWantsDelete) | // Bit 0 (0x0001): kWantsDelete
			// static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kForcedPersistent) | // Bit 1 (0x0002): kForcedPersistent
			// static_cast<std::uint16_t>(0x0004) | // Bit 2 (0x0004) : unnamed in CommonLibSSE-NG
			// static_cast<std::uint16_t>(0x0008) | // Bit 3 (0x0008) : unnamed in CommonLibSSE-NG
			// static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kNoFavorAllowed) | // Bit 4 (0x0010): kNoFavorAllowed
			// static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kIsSkyObject) | // Bit 5 (0x0020): kIsSkyObject
			0
		};
		static constexpr std::uint16_t InGameFlagFinalMask = {
			static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kWantsDelete) | // Bit 0 (0x0001): kWantsDelete
			static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kForcedPersistent) | // Bit 1 (0x0002): kForcedPersistent
			static_cast<std::uint16_t>(0x0004) | // Bit 2 (0x0004) : unnamed in CommonLibSSE-NG
			static_cast<std::uint16_t>(0x0008) | // Bit 3 (0x0008) : unnamed in CommonLibSSE-NG
			static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kNoFavorAllowed) | // Bit 4 (0x0010): kNoFavorAllowed
			static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kIsSkyObject) | // Bit 5 (0x0020): kIsSkyObject
			0
			// The rest of the bits are not even restored in LoadGame().
		};
		static_assert(InGameFlagFinalMask == 0x3Fu); // The final mask should match the expected value based on the defined flags.
		
		// Validate Target Reference
		if (!TargetRef) [[unlikely]] return RevertResult::INVALID_REFERENCE;
		// Backup Values
		const std::uint32_t OriginalFormFlags = TargetRef->formFlags;
		const std::uint16_t OriginalInGameFlags = TargetRef->inGameFormFlags.underlying();
		// Check if the flags are already in the desired state
		const bool OriginalFormFlagsMatch = (OriginalFormFlags & FormFlagFinalMask) == (FormFlags & FormFlagFinalMask);
		const bool OriginalInGameFlagsMatch = (OriginalInGameFlags & InGameFlagFinalMask) == (InGameFlags & InGameFlagFinalMask);
		if (OriginalFormFlagsMatch && OriginalInGameFlagsMatch) [[likely]] return RevertResult::NOT_CHANGED;
		// Apply the flag masks and update the flags
		const std::uint32_t RevertedFormFlags = (OriginalFormFlags & ~FormFlagMask) | (FormFlags & FormFlagMask);
		const std::uint16_t RevertedInGameFlags = static_cast<std::uint16_t>((OriginalInGameFlags & ~InGameFlagMask) | (InGameFlags & InGameFlagMask));
		// Apply the reverted flags to the target reference
		TargetRef->formFlags = RevertedFormFlags;
		TargetRef->inGameFormFlags = static_cast<RE::TESForm::InGameFormFlag>(RevertedInGameFlags);
		// Check for full reversion
		const bool RevertedFormFlagsMatch = (RevertedFormFlags & FormFlagFinalMask) == (FormFlags & FormFlagFinalMask);
		const bool RevertedInGameFlagsMatch = (RevertedInGameFlags & InGameFlagFinalMask) == (InGameFlags & InGameFlagFinalMask);
		if (RevertedFormFlagsMatch && RevertedInGameFlagsMatch) [[likely]] return RevertResult::FULLY_REVERTED;
		return RevertResult::FLAG_NOT_IMPLEMENTED;
	}
}
