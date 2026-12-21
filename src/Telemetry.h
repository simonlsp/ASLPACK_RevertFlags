#pragma once

namespace SaveFix
{
	struct RevertEvent
	{
		std::uint32_t sessionId = 0;
		RE::FormID    formID = 0;
		RE::FormID    baseFormID = 0;
		RE::FormID    cellFormID = 0;
		std::uint32_t oldChangeFlags = 0;
		std::uint32_t targetChangeFlags = 0;
		std::uint32_t controlFlags = 0;
		std::uint32_t managerFlags = 0;
		std::uint32_t baselineFormFlags = 0;
		std::uint32_t formFlagsBefore = 0;
		std::uint32_t formFlagsAfter = 0;
		std::uint32_t formFlagsWritten = 0;
		std::uint16_t baselineInGameFlags = 0;
		std::uint16_t inGameBefore = 0;
		std::uint16_t inGameAfter = 0;
		std::uint16_t inGameWritten = 0;
		std::uint8_t  formType = 0;
		std::uint8_t  hasBaseline = 0;
		std::uint8_t  isCandidate = 0;
		std::uint8_t  didWrite = 0;
		std::uint8_t  wroteBeforeOriginal = 0;
		std::uint8_t  skipReason = 0;  // 0=none, 1=notLoading, 2=noBaseline, 3=identityMismatch, 4=deleted, 5=parentChild, 6=persistMismatch, 7=controlFlags, 8=alreadyMatches
		std::uint8_t  parentChildFlags = 0;  // bit0=parent, bit1=children
		std::uint8_t  watched = 0;
	};

	struct Counters
	{
		std::atomic<std::uint64_t> totalRevertCalls{ 0 };
		std::atomic<std::uint64_t> loadingRevertCalls{ 0 };
		std::atomic<std::uint64_t> baselineHits{ 0 };
		std::atomic<std::uint64_t> candidates{ 0 };
		std::atomic<std::uint64_t> appliedWrites{ 0 };
		std::atomic<std::uint64_t> skippedEnableParentChild{ 0 };
		std::atomic<std::uint64_t> skippedPersistMismatch{ 0 };
		std::atomic<std::uint64_t> skippedIdentityMismatch{ 0 };
		std::atomic<std::uint64_t> skippedControlFlags{ 0 };
		std::atomic<std::uint64_t> revertOnlyWithNonZeroTarget{ 0 };
		std::atomic<std::uint64_t> nonBaselineOldKFlagsDynamic{ 0 };
		std::atomic<std::uint64_t> nonBaselineOldKFlagsPluginTemp{ 0 };
		std::atomic<std::uint64_t> nonBaselineOldKFlagsPluginPersist{ 0 };
		std::atomic<std::uint64_t> nonBaselineOldKFlagsNonRef{ 0 };
		std::atomic<std::uint64_t> droppedEvents{ 0 };
	};

	class Telemetry
	{
	public:
		static void          BeginLoadSession();
		static std::uint32_t CurrentSessionId() noexcept;
		static Counters&     GetCounters() noexcept;

		// Lock-free, allocation-free recording safe inside Revert hook.
		static void Record(const RevertEvent& a_event) noexcept;
		static void TrackTouchedForm(RE::FormID a_formID) noexcept;

		// Safe to call at kPostLoadGame (outside save-load lock).
		static void FlushAndSamplePostLoad(bool a_loadSucceeded);
	};
}
