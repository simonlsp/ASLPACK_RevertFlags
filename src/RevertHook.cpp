#include "RevertHook.h"

#include "Baseline.h"
#include "Config.h"
#include "Telemetry.h"

#include <MinHook.h>

namespace SaveFix
{
	namespace
	{
		using RevertFn = void (*)(RE::TESObjectREFR*, RE::BGSLoadFormBuffer*);

		constexpr std::size_t   kRevertVTableSlot = 0x12;  // TESForm::Revert (+0x90)
		constexpr std::uint32_t kChangeFlagKFlags = 1u << 0;
		constexpr std::uint32_t kControlSkipForm = 1u << 0;
		constexpr std::uint32_t kControlFormPending = 1u << 1;
		constexpr std::uint32_t kControlRevertOnly = 1u << 2;
		constexpr std::uint32_t kControlConstructed = 1u << 3;
		constexpr std::uint32_t kBlockingControlMask = kControlSkipForm | kControlFormPending | kControlConstructed;

		RevertFn          g_originalRevert = nullptr;
		std::atomic<bool> g_installed{ false };

		bool ApplyMaskedWrite(RE::TESObjectREFR* a_ref, const BaselineEntry& a_entry, const Config& a_cfg, std::uint32_t& a_outFlags, std::uint16_t& a_outInGame) noexcept
		{
			bool wrote = false;

			const std::uint32_t formMask = a_cfg.formFlagsRevertMask & Config::kAllowedRefFormFlagsMask;
			const std::uint32_t curFlags = a_ref->formFlags;
			const std::uint32_t newFlags = (curFlags & ~formMask) | (a_entry.initialFormFlags & formMask);
			if (formMask != 0 && newFlags != curFlags) {
				a_ref->formFlags = newFlags;
				wrote = true;
			}
			a_outFlags = a_ref->formFlags;

			const std::uint16_t inGameMask = a_cfg.inGameFlagsRevertMask & Config::kAllowedInGameFlagsMask;
			const std::uint16_t curInGame = a_ref->inGameFormFlags.underlying();
			const std::uint16_t newInGame = static_cast<std::uint16_t>((curInGame & ~inGameMask) | (a_entry.initialInGameFlags & inGameMask));
			if (inGameMask != 0 && newInGame != curInGame) {
				a_ref->inGameFormFlags = static_cast<RE::TESForm::InGameFormFlag>(newInGame);
				wrote = true;
			}
			a_outInGame = a_ref->inGameFormFlags.underlying();

			return wrote;
		}

		std::uint8_t CheckEligibility(
			RE::TESObjectREFR*   a_ref,
			const BaselineEntry* a_entry,
			const Config&        a_cfg,
			bool                 a_isLoading,
			std::uint32_t        a_controlFlags,
			bool                 a_hasParent,
			bool                 a_hasChildren,
			RE::FormID           a_baseFormID,
			std::uint8_t         a_formType,
			std::uint32_t        a_formFlags) noexcept
		{
			if (!a_isLoading) {
				return 1;  // notLoading
			}
			if (!a_entry) {
				return 2;  // noBaseline
			}
			if (a_entry->formType != a_formType || a_entry->baseFormID != a_baseFormID) {
				return 3;  // identityMismatch
			}
			if ((a_formFlags & RE::TESObjectREFR::RecordFlags::kDeleted) != 0) {
				return 4;  // deleted
			}
			if (a_cfg.skipWithEnableParentOrChildren &&
				(a_hasParent || a_hasChildren || a_entry->HasEnableParent() || a_entry->HasEnableChildren())) {
				return 5;  // parentChild
			}
			if (a_cfg.requirePersistentMatch) {
				const bool curPersist = (a_formFlags & RE::TESObjectREFR::RecordFlags::kPersistent) != 0;
				const bool curOrigPersist = (a_ref->inGameFormFlags.underlying() & static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kRefOriginalPersistent)) != 0;
				if (curPersist != curOrigPersist || a_entry->HasPersistentFlag() != a_entry->HasRefOriginalPersistent()) {
					return 6;  // persistMismatch
				}
			}
			if ((a_controlFlags & kBlockingControlMask) != 0) {
				return 7;  // controlFlags
			}
			return 0;  // eligible
		}

		void RevertDetour(RE::TESObjectREFR* a_this, RE::BGSLoadFormBuffer* a_buf)
		{
			auto& counters = Telemetry::GetCounters();
			counters.totalRevertCalls.fetch_add(1, std::memory_order_relaxed);

			if (!a_this || !a_buf) {
				g_originalRevert(a_this, a_buf);
				return;
			}

			const auto& cfg = GetConfig();

			auto*               saveLoad = RE::BGSSaveLoadGame::GetSingleton();
			const std::uint32_t managerFlags = saveLoad ? saveLoad->GetRuntimeData2().flags.underlying() : 0u;
			const bool          isLoading = (managerFlags & static_cast<std::uint32_t>(RE::BGSSaveLoadGame::Flags::kLoading)) != 0;
			if (isLoading) {
				counters.loadingRevertCalls.fetch_add(1, std::memory_order_relaxed);
			}

			const RE::FormID    formID = a_this->GetFormID();
			const std::uint8_t  formType = static_cast<std::uint8_t>(a_this->GetFormType());
			auto*               baseObj = a_this->GetBaseObject();
			const RE::FormID    baseFormID = baseObj ? baseObj->GetFormID() : 0u;
			auto*               cell = a_this->GetParentCell();
			const RE::FormID    cellFormID = cell ? cell->GetFormID() : 0u;
			const std::uint32_t oldChangeFlags = a_buf->oldChangeFlags;
			const std::uint32_t targetChangeFlags = a_buf->changeFlags;
			const std::uint32_t controlFlags = a_buf->flags.underlying();
			const std::uint32_t formFlagsBefore = a_this->formFlags;
			const std::uint16_t inGameBefore = a_this->inGameFormFlags.underlying();

			if (isLoading && (controlFlags & kControlRevertOnly) != 0 && targetChangeFlags != 0) {
				counters.revertOnlyWithNonZeroTarget.fetch_add(1, std::memory_order_relaxed);
			}

			const bool hasParent = a_this->extraList.HasType(RE::ExtraDataType::kEnableStateParent);
			const bool hasChildren = a_this->extraList.HasType(RE::ExtraDataType::kEnableStateChildren);
			const auto* entry = Baseline::Find(formID);
			const bool watched = (entry && entry->IsWatched()) || Baseline::IsWatched(formID);

			if (entry) {
				counters.baselineHits.fetch_add(1, std::memory_order_relaxed);
			} else if (isLoading && (oldChangeFlags & kChangeFlagKFlags) != 0) {
				if (formID >= 0xFF000000u) {
					counters.nonBaselineOldKFlagsDynamic.fetch_add(1, std::memory_order_relaxed);
				} else if (formType != static_cast<std::uint8_t>(RE::FormType::ActorCharacter) &&
						   formType != static_cast<std::uint8_t>(RE::FormType::Reference)) {
					counters.nonBaselineOldKFlagsNonRef.fetch_add(1, std::memory_order_relaxed);
				} else if ((inGameBefore & static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kRefOriginalPersistent)) != 0) {
					counters.nonBaselineOldKFlagsPluginPersist.fetch_add(1, std::memory_order_relaxed);
				} else {
					counters.nonBaselineOldKFlagsPluginTemp.fetch_add(1, std::memory_order_relaxed);
				}
			}

			const bool isCandidate = ((oldChangeFlags & kChangeFlagKFlags) != 0) && ((targetChangeFlags & kChangeFlagKFlags) == 0);
			if (isLoading && entry && isCandidate) {
				counters.candidates.fetch_add(1, std::memory_order_relaxed);
			}

			std::uint8_t  skipReason = 0;
			bool          didWrite = false;
			std::uint32_t writtenFlags = formFlagsBefore;
			std::uint16_t writtenInGame = inGameBefore;

			if (isCandidate && cfg.enableWrite && cfg.writeBeforeOriginal) {
				skipReason = CheckEligibility(a_this, entry, cfg, isLoading, controlFlags, hasParent, hasChildren, baseFormID, formType, formFlagsBefore);
				if (skipReason == 0) {
					didWrite = ApplyMaskedWrite(a_this, *entry, cfg, writtenFlags, writtenInGame);
					if (!didWrite) {
						skipReason = 8;  // alreadyMatches
					} else {
						counters.appliedWrites.fetch_add(1, std::memory_order_relaxed);
					}
				}
			}

			g_originalRevert(a_this, a_buf);

			const std::uint32_t formFlagsAfter = a_this->formFlags;
			const std::uint16_t inGameAfter = a_this->inGameFormFlags.underlying();

			if (isCandidate && (!cfg.enableWrite || !cfg.writeBeforeOriginal)) {
				writtenFlags = formFlagsAfter;
				writtenInGame = inGameAfter;
				skipReason = CheckEligibility(a_this, entry, cfg, isLoading, controlFlags, hasParent, hasChildren, baseFormID, formType, formFlagsAfter);
				if (skipReason == 0 && cfg.enableWrite) {
					didWrite = ApplyMaskedWrite(a_this, *entry, cfg, writtenFlags, writtenInGame);
					if (!didWrite) {
						skipReason = 8;  // alreadyMatches
					} else {
						counters.appliedWrites.fetch_add(1, std::memory_order_relaxed);
					}
				}
			}

			if (!didWrite) {
				writtenFlags = formFlagsAfter;
				writtenInGame = inGameAfter;
			}

			if (isCandidate && entry) {
				switch (skipReason) {
				case 3:
					counters.skippedIdentityMismatch.fetch_add(1, std::memory_order_relaxed);
					break;
				case 5:
					counters.skippedEnableParentChild.fetch_add(1, std::memory_order_relaxed);
					break;
				case 6:
					counters.skippedPersistMismatch.fetch_add(1, std::memory_order_relaxed);
					break;
				case 7:
					counters.skippedControlFlags.fetch_add(1, std::memory_order_relaxed);
					break;
				default:
					break;
				}
			}

			const bool hasDiff = entry != nullptr &&
			                     (((formFlagsAfter ^ entry->initialFormFlags) & Config::kAllowedRefFormFlagsMask) != 0 ||
			                      ((inGameAfter ^ entry->initialInGameFlags) & Config::kAllowedInGameFlagsMask) != 0);

			const bool shouldLog = watched ||
			                       (isLoading && entry && (isCandidate || hasDiff)) ||
			                       (!cfg.logOnlyCandidatesOrWatched && entry != nullptr);

			if (shouldLog) {
				if (watched || (isLoading && entry && isCandidate)) {
					Telemetry::TrackTouchedForm(formID);
				}

				RevertEvent ev{};
				ev.sessionId = Telemetry::CurrentSessionId();
				ev.formID = formID;
				ev.baseFormID = baseFormID;
				ev.cellFormID = cellFormID;
				ev.oldChangeFlags = oldChangeFlags;
				ev.targetChangeFlags = targetChangeFlags;
				ev.controlFlags = controlFlags;
				ev.managerFlags = managerFlags;
				ev.baselineFormFlags = entry ? entry->initialFormFlags : 0u;
				ev.baselineInGameFlags = entry ? entry->initialInGameFlags : 0u;
				ev.formFlagsBefore = formFlagsBefore;
				ev.inGameBefore = inGameBefore;
				ev.formFlagsAfter = formFlagsAfter;
				ev.inGameAfter = inGameAfter;
				ev.formFlagsWritten = writtenFlags;
				ev.inGameWritten = writtenInGame;
				ev.formType = formType;
				ev.hasBaseline = entry ? 1u : 0u;
				ev.isCandidate = isCandidate ? 1u : 0u;
				ev.didWrite = didWrite ? 1u : 0u;
				ev.wroteBeforeOriginal = cfg.writeBeforeOriginal ? 1u : 0u;
				ev.skipReason = skipReason;
				ev.parentChildFlags = static_cast<std::uint8_t>((hasParent ? 1u : 0u) | (hasChildren ? 2u : 0u));
				ev.watched = watched ? 1u : 0u;
				Telemetry::Record(ev);
			}
		}
	}

	bool RevertHook::Install()
	{
		if (g_installed.load(std::memory_order_acquire)) {
			return true;
		}

		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_TESObjectREFR[0] };
		const auto                      vtblAddr = vtbl.address();
		if (vtblAddr == 0) {
			logger::error("Failed to resolve VTABLE_TESObjectREFR[0].");
			return false;
		}

		const auto targetAddr = *reinterpret_cast<const std::uintptr_t*>(vtblAddr + kRevertVTableSlot * sizeof(std::uintptr_t));
		if (targetAddr == 0) {
			logger::error("VTABLE_TESObjectREFR[0] slot 0x{:X} is null.", kRevertVTableSlot);
			return false;
		}

		const auto& module = REL::Module::get();
		const auto  base = module.base();
		const auto  textSeg = module.segment(REL::Segment::textx);
		const auto  textStart = textSeg.address();
		const auto  textEnd = textStart + textSeg.size();
		const auto  rva = targetAddr - base;

		if (targetAddr < textStart || targetAddr >= textEnd) {
			logger::warn(
				"Resolved TESObjectREFR::Revert (0x{:016X}) is outside Skyrim .text segment [0x{:016X}, 0x{:016X}); another hook may be active. Refusing to detour for safety.",
				targetAddr,
				textStart,
				textEnd);
			return false;
		}

		const auto* bytes = reinterpret_cast<const std::uint8_t*>(targetAddr);
		logger::info(
			"Resolved TESObjectREFR::Revert via VTABLE slot 0x{:X}: VA=0x{:016X}, RVA=0x{:X}, prologue={:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X}",
			kRevertVTableSlot,
			targetAddr,
			rva,
			bytes[0], bytes[1], bytes[2], bytes[3],
			bytes[4], bytes[5], bytes[6], bytes[7],
			bytes[8], bytes[9], bytes[10], bytes[11],
			bytes[12], bytes[13], bytes[14], bytes[15]);

		if (const auto status = ::MH_Initialize(); status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
			logger::error("MH_Initialize failed: {}", ::MH_StatusToString(status));
			return false;
		}

		void* targetPtr = reinterpret_cast<void*>(targetAddr);
		void* origPtr = nullptr;
		if (const auto status = ::MH_CreateHook(targetPtr, reinterpret_cast<void*>(&RevertDetour), &origPtr); status != MH_OK) {
			logger::error("MH_CreateHook failed: {}", ::MH_StatusToString(status));
			return false;
		}

		g_originalRevert = reinterpret_cast<RevertFn>(origPtr);

		if (const auto status = ::MH_EnableHook(targetPtr); status != MH_OK) {
			logger::error("MH_EnableHook failed: {}", ::MH_StatusToString(status));
			::MH_RemoveHook(targetPtr);
			g_originalRevert = nullptr;
			return false;
		}

		g_installed.store(true, std::memory_order_release);
		logger::info("MinHook detour installed on TESObjectREFR::Revert successfully.");
		return true;
	}

	bool RevertHook::IsInstalled() noexcept
	{
		return g_installed.load(std::memory_order_acquire);
	}
}
