#include "Telemetry.h"

#include "Baseline.h"
#include "Config.h"

namespace SaveFix
{
	namespace
	{
		constexpr std::size_t kRingCapacity = 4096;
		constexpr std::size_t kTouchedCapacity = 256;

		struct RingSlot
		{
			std::atomic<bool> ready{ false };
			RevertEvent       event{};
		};

		std::array<RingSlot, kRingCapacity>       g_ring{};
		std::atomic<std::size_t>                  g_writeIdx{ 0 };
		std::size_t                               g_readIdx{ 0 };
		std::array<RE::FormID, kTouchedCapacity>  g_touched{};
		std::atomic<std::size_t>                  g_touchedCount{ 0 };
		std::atomic<std::uint32_t>                g_sessionId{ 0 };
		Counters                                  g_counters{};

		const char* SkipReasonName(std::uint8_t a_reason) noexcept
		{
			switch (a_reason) {
			case 0:
				return "none";
			case 1:
				return "notLoading";
			case 2:
				return "noBaseline";
			case 3:
				return "identityMismatch";
			case 4:
				return "deleted";
			case 5:
				return "parentChild";
			case 6:
				return "persistMismatch";
			case 7:
				return "controlFlags";
			case 8:
				return "alreadyMatches";
			default:
				return "unknown";
			}
		}

		void ResetCounters() noexcept
		{
			g_counters.totalRevertCalls.store(0, std::memory_order_relaxed);
			g_counters.loadingRevertCalls.store(0, std::memory_order_relaxed);
			g_counters.baselineHits.store(0, std::memory_order_relaxed);
			g_counters.candidates.store(0, std::memory_order_relaxed);
			g_counters.appliedWrites.store(0, std::memory_order_relaxed);
			g_counters.skippedEnableParentChild.store(0, std::memory_order_relaxed);
			g_counters.skippedPersistMismatch.store(0, std::memory_order_relaxed);
			g_counters.skippedIdentityMismatch.store(0, std::memory_order_relaxed);
			g_counters.skippedControlFlags.store(0, std::memory_order_relaxed);
			g_counters.revertOnlyWithNonZeroTarget.store(0, std::memory_order_relaxed);
			g_counters.nonBaselineOldKFlagsDynamic.store(0, std::memory_order_relaxed);
			g_counters.nonBaselineOldKFlagsPluginTemp.store(0, std::memory_order_relaxed);
			g_counters.nonBaselineOldKFlagsPluginPersist.store(0, std::memory_order_relaxed);
			g_counters.nonBaselineOldKFlagsNonRef.store(0, std::memory_order_relaxed);
			g_counters.droppedEvents.store(0, std::memory_order_relaxed);
		}
	}

	void Telemetry::BeginLoadSession()
	{
		const auto id = g_sessionId.fetch_add(1, std::memory_order_acq_rel) + 1;
		g_touchedCount.store(0, std::memory_order_release);
		ResetCounters();
		logger::info("=== Load session {} started ===", id);
	}

	std::uint32_t Telemetry::CurrentSessionId() noexcept
	{
		return g_sessionId.load(std::memory_order_acquire);
	}

	Counters& Telemetry::GetCounters() noexcept
	{
		return g_counters;
	}

	void Telemetry::Record(const RevertEvent& a_event) noexcept
	{
		const std::size_t idx = g_writeIdx.fetch_add(1, std::memory_order_acq_rel) % kRingCapacity;
		auto&             slot = g_ring[idx];
		if (slot.ready.load(std::memory_order_acquire)) {
			g_counters.droppedEvents.fetch_add(1, std::memory_order_relaxed);
		}
		slot.event = a_event;
		slot.ready.store(true, std::memory_order_release);
	}

	void Telemetry::TrackTouchedForm(RE::FormID a_formID) noexcept
	{
		const std::size_t count = g_touchedCount.load(std::memory_order_acquire);
		const std::size_t limit = (std::min)(count, kTouchedCapacity);
		for (std::size_t i = 0; i < limit; ++i) {
			if (g_touched[i] == a_formID) {
				return;
			}
		}
		const std::size_t idx = g_touchedCount.fetch_add(1, std::memory_order_acq_rel);
		if (idx < kTouchedCapacity) {
			g_touched[idx] = a_formID;
		}
	}

	void Telemetry::FlushAndSamplePostLoad(bool a_loadSucceeded)
	{
		const auto session = CurrentSessionId();
		std::size_t flushed = 0;

		for (std::size_t step = 0; step < kRingCapacity; ++step) {
			const std::size_t idx = (g_readIdx + step) % kRingCapacity;
			auto&             slot = g_ring[idx];
			if (!slot.ready.load(std::memory_order_acquire)) {
				continue;
			}
			const RevertEvent ev = slot.event;
			slot.ready.store(false, std::memory_order_release);
			++flushed;

			const std::uint32_t formDiff = (ev.hasBaseline != 0)
			                                 ? ((ev.formFlagsAfter ^ ev.baselineFormFlags) & Config::kAllowedRefFormFlagsMask)
			                                 : 0u;
			const std::uint16_t inGameDiff = (ev.hasBaseline != 0)
			                                   ? static_cast<std::uint16_t>((ev.inGameAfter ^ ev.baselineInGameFlags) & Config::kAllowedInGameFlagsMask)
			                                   : 0u;

			logger::info(
				"[S{}] Revert form=0x{:08X} type=0x{:02X} base=0x{:08X} cell=0x{:08X} | old=0x{:08X} target=0x{:08X} ctrl=0x{:08X} mgr=0x{:08X} | B=0x{:08X}/0x{:04X} pre=0x{:08X}/0x{:04X} post=0x{:08X}/0x{:04X} diff=0x{:08X}/0x{:04X} | cand={} write={}({}) new=0x{:08X}/0x{:04X} skip={} pc=0x{:X} watch={}",
				ev.sessionId,
				ev.formID,
				ev.formType,
				ev.baseFormID,
				ev.cellFormID,
				ev.oldChangeFlags,
				ev.targetChangeFlags,
				ev.controlFlags,
				ev.managerFlags,
				ev.baselineFormFlags,
				ev.baselineInGameFlags,
				ev.formFlagsBefore,
				ev.inGameBefore,
				ev.formFlagsAfter,
				ev.inGameAfter,
				formDiff,
				inGameDiff,
				ev.isCandidate,
				ev.didWrite,
				ev.wroteBeforeOriginal ? "pre" : "post",
				ev.formFlagsWritten,
				ev.inGameWritten,
				SkipReasonName(ev.skipReason),
				ev.parentChildFlags,
				ev.watched);
		}
		g_readIdx = (g_readIdx + flushed) % kRingCapacity;

		logger::info(
			"[S{}] Summary (loadSucceeded={}): flushed={}, dropped={}, total={}, loading={}, baseHits={}, cands={}, writes={}, skipPC={}, skipPersist={}, skipId={}, skipCtrl={}, revertOnlyNonZeroTarget={}, nonBaseOldKFlags[dyn={}, temp={}, persist={}, nonRef={}]",
			session,
			a_loadSucceeded,
			flushed,
			g_counters.droppedEvents.load(std::memory_order_relaxed),
			g_counters.totalRevertCalls.load(std::memory_order_relaxed),
			g_counters.loadingRevertCalls.load(std::memory_order_relaxed),
			g_counters.baselineHits.load(std::memory_order_relaxed),
			g_counters.candidates.load(std::memory_order_relaxed),
			g_counters.appliedWrites.load(std::memory_order_relaxed),
			g_counters.skippedEnableParentChild.load(std::memory_order_relaxed),
			g_counters.skippedPersistMismatch.load(std::memory_order_relaxed),
			g_counters.skippedIdentityMismatch.load(std::memory_order_relaxed),
			g_counters.skippedControlFlags.load(std::memory_order_relaxed),
			g_counters.revertOnlyWithNonZeroTarget.load(std::memory_order_relaxed),
			g_counters.nonBaselineOldKFlagsDynamic.load(std::memory_order_relaxed),
			g_counters.nonBaselineOldKFlagsPluginTemp.load(std::memory_order_relaxed),
			g_counters.nonBaselineOldKFlagsPluginPersist.load(std::memory_order_relaxed),
			g_counters.nonBaselineOldKFlagsNonRef.load(std::memory_order_relaxed));

		std::vector<RE::FormID> toSample = Baseline::GetWatchedFormIDs();
		const std::size_t       touchedCount = (std::min)(g_touchedCount.load(std::memory_order_acquire), kTouchedCapacity);
		for (std::size_t i = 0; i < touchedCount; ++i) {
			toSample.push_back(g_touched[i]);
		}
		std::sort(toSample.begin(), toSample.end());
		toSample.erase(std::unique(toSample.begin(), toSample.end()), toSample.end());

		for (const auto id : toSample) {
			auto* form = RE::TESForm::LookupByID(id);
			if (!form) {
				logger::info("[S{}] PostLoad 0x{:08X}: NOT FOUND", session, id);
				continue;
			}
			auto* ref = form->AsReference();
			auto* cell = ref ? ref->GetParentCell() : nullptr;
			const auto* entry = Baseline::Find(id);
			const std::uint32_t curFlags = form->GetFormFlags();
			const std::uint16_t curInGame = form->inGameFormFlags.underlying();
			const std::uint32_t baseFlags = entry ? entry->initialFormFlags : 0u;
			const std::uint16_t baseInGame = entry ? entry->initialInGameFlags : 0u;
			const std::uint32_t diffFlags = entry ? ((curFlags ^ baseFlags) & Config::kAllowedRefFormFlagsMask) : 0u;
			const std::uint16_t diffInGame = entry ? static_cast<std::uint16_t>((curInGame ^ baseInGame) & Config::kAllowedInGameFlagsMask) : 0u;

			logger::info(
				"[S{}] PostLoad 0x{:08X}: cur=0x{:08X}/0x{:04X} (disabled={}) B=0x{:08X}/0x{:04X} (hasB={}) diff=0x{:08X}/0x{:04X} cell=0x{:08X}",
				session,
				id,
				curFlags,
				curInGame,
				(curFlags & Config::kDisabledFlag) != 0,
				baseFlags,
				baseInGame,
				entry != nullptr,
				diffFlags,
				diffInGame,
				cell ? cell->GetFormID() : 0u);
		}
	}
}
