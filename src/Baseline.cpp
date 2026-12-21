#include "Baseline.h"

#include "Config.h"

namespace SaveFix
{
	namespace
	{
		std::atomic<bool>          g_built{ false };
		std::vector<BaselineEntry> g_entries;
		std::vector<RE::FormID>    g_watchedFormIDs;

		bool IsTargetFormType(RE::FormType a_type, bool a_includeREFR) noexcept
		{
			if (a_type == RE::FormType::ActorCharacter) {
				return true;
			}
			if (a_includeREFR && a_type == RE::FormType::Reference) {
				return true;
			}
			return false;
		}

		std::vector<RE::FormID> ResolveWatchedFormIDs(const Config& a_cfg)
		{
			std::vector<RE::FormID> resolved;
			auto*                   dataHandler = RE::TESDataHandler::GetSingleton();

			for (const auto& spec : a_cfg.watchedSpecs) {
				RE::FormID id = 0;
				if (spec.pluginName.empty()) {
					id = spec.formID;
				} else if (dataHandler) {
					id = dataHandler->LookupFormID(spec.formID, spec.pluginName);
					if (id == 0) {
						logger::info("Watched form {}:0x{:06X} not loaded in current load order.", spec.pluginName, spec.formID);
					} else {
						logger::info("Resolved watched form {}:0x{:06X} -> 0x{:08X}.", spec.pluginName, spec.formID, id);
					}
				}
				if (id != 0) {
					resolved.push_back(id);
				}
			}

			std::sort(resolved.begin(), resolved.end());
			resolved.erase(std::unique(resolved.begin(), resolved.end()), resolved.end());
			return resolved;
		}

		bool ContainsSorted(const std::vector<RE::FormID>& a_vec, RE::FormID a_id) noexcept
		{
			return std::binary_search(a_vec.begin(), a_vec.end(), a_id);
		}
	}

	void Baseline::BuildOnce()
	{
		bool expected = false;
		if (!g_built.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
			logger::info("Baseline::BuildOnce skipped (already built with {} entries).", g_entries.size());
			return;
		}

		const auto& cfg = GetConfig();
		g_watchedFormIDs = ResolveWatchedFormIDs(cfg);

		const auto [formMap, mapLock] = RE::TESForm::GetAllForms();
		if (!formMap) {
			logger::error("TESForm::GetAllForms() returned null map; baseline is empty.");
			return;
		}

		std::size_t scanned = 0;
		std::size_t skippedDynamic = 0;
		std::size_t skippedNonPersist = 0;
		std::size_t skippedDeleted = 0;
		std::size_t skippedPersistMismatch = 0;
		std::size_t countEnableParentOrChild = 0;

		std::vector<BaselineEntry> built;
		built.reserve(4096);

		{
			const RE::BSReadLockGuard guard{ mapLock.get() };
			for (const auto& [formID, form] : *formMap) {
				++scanned;
				if (!form || form->IsPlayer() || form->IsPlayerRef()) {
					continue;
				}
				if (formID == 0 || formID >= 0xFF000000u) {
					++skippedDynamic;
					continue;
				}

				const auto formType = form->GetFormType();
				const bool watched = ContainsSorted(g_watchedFormIDs, formID);
				if (!IsTargetFormType(formType, cfg.includeREFR) && !watched) {
					continue;
				}

				auto* ref = form->AsReference();
				if (!ref) {
					continue;
				}

				const std::uint32_t formFlags = form->GetFormFlags();
				const std::uint16_t inGameFlags = form->inGameFormFlags.underlying();
				const bool          hasPersistFlag = (formFlags & RE::TESObjectREFR::RecordFlags::kPersistent) != 0;
				const bool          hasOrigPersist = (inGameFlags & static_cast<std::uint16_t>(RE::TESForm::InGameFormFlag::kRefOriginalPersistent)) != 0;
				const bool          isDeleted = (formFlags & RE::TESForm::RecordFlags::kDeleted) != 0;

				if (!hasPersistFlag && !watched) {
					++skippedNonPersist;
					continue;
				}
				if (isDeleted && !watched) {
					++skippedDeleted;
					continue;
				}
				if (hasPersistFlag != hasOrigPersist) {
					++skippedPersistMismatch;
				}

				const bool hasParent = ref->extraList.HasType(RE::ExtraDataType::kEnableStateParent);
				const bool hasChildren = ref->extraList.HasType(RE::ExtraDataType::kEnableStateChildren);
				if (hasParent || hasChildren) {
					++countEnableParentOrChild;
				}

				std::uint8_t meta = 0;
				if (hasParent) {
					meta |= BaselineEntry::kMetaHasEnableParent;
				}
				if (hasChildren) {
					meta |= BaselineEntry::kMetaHasEnableChildren;
				}
				if (hasPersistFlag) {
					meta |= BaselineEntry::kMetaPersistentFlag;
				}
				if (hasOrigPersist) {
					meta |= BaselineEntry::kMetaRefOriginalPersistent;
				}
				if (watched) {
					meta |= BaselineEntry::kMetaWatched;
				}

				auto* base = ref->GetBaseObject();
				built.push_back(BaselineEntry{
					.formID = formID,
					.baseFormID = base ? base->GetFormID() : 0,
					.initialFormFlags = formFlags,
					.initialInGameFlags = inGameFlags,
					.formType = static_cast<std::uint8_t>(formType),
					.metaFlags = meta,
				});
			}
		}

		std::sort(built.begin(), built.end(), [](const BaselineEntry& a_lhs, const BaselineEntry& a_rhs) {
			return a_lhs.formID < a_rhs.formID;
		});

		g_entries = std::move(built);

		logger::info(
			"Baseline built: entries={}, scanned={}, skippedDynamic={}, skippedNonPersist={}, skippedDeleted={}, persistFlagMismatch={}, withEnableParentOrChild={}",
			g_entries.size(),
			scanned,
			skippedDynamic,
			skippedNonPersist,
			skippedDeleted,
			skippedPersistMismatch,
			countEnableParentOrChild);

		for (const auto id : g_watchedFormIDs) {
			if (const auto* entry = Find(id)) {
				logger::info(
					"Baseline watched 0x{:08X}: type=0x{:02X}, base=0x{:08X}, formFlags=0x{:08X} (disabled={}, persist0x400={}), inGame=0x{:04X} (origPersist0x40={}), parent={}, children={}",
					entry->formID,
					entry->formType,
					entry->baseFormID,
					entry->initialFormFlags,
					entry->InitialDisabled(),
					entry->HasPersistentFlag(),
					entry->initialInGameFlags,
					entry->HasRefOriginalPersistent(),
					entry->HasEnableParent(),
					entry->HasEnableChildren());
			} else {
				logger::warn("Baseline watched 0x{:08X}: NOT FOUND in TESForm::GetAllForms() at kDataLoaded.", id);
			}
		}
	}

	const BaselineEntry* Baseline::Find(RE::FormID a_formID) noexcept
	{
		if (!g_built.load(std::memory_order_acquire) || g_entries.empty()) {
			return nullptr;
		}
		const auto it = std::lower_bound(g_entries.begin(), g_entries.end(), a_formID, [](const BaselineEntry& a_entry, RE::FormID a_id) {
			return a_entry.formID < a_id;
		});
		if (it == g_entries.end() || it->formID != a_formID) {
			return nullptr;
		}
		return std::addressof(*it);
	}

	bool Baseline::IsWatched(RE::FormID a_formID) noexcept
	{
		return ContainsSorted(g_watchedFormIDs, a_formID);
	}

	bool Baseline::IsBuilt() noexcept
	{
		return g_built.load(std::memory_order_acquire);
	}

	const std::vector<RE::FormID>& Baseline::GetWatchedFormIDs() noexcept
	{
		return g_watchedFormIDs;
	}
}
