#pragma once

namespace SaveFix
{
	struct BaselineEntry
	{
		RE::FormID    formID = 0;
		RE::FormID    baseFormID = 0;
		std::uint32_t initialFormFlags = 0;
		std::uint16_t initialInGameFlags = 0;
		std::uint8_t  formType = 0;
		std::uint8_t  metaFlags = 0;

		static constexpr std::uint8_t kMetaHasEnableParent = 1u << 0;
		static constexpr std::uint8_t kMetaHasEnableChildren = 1u << 1;
		static constexpr std::uint8_t kMetaPersistentFlag = 1u << 2;
		static constexpr std::uint8_t kMetaRefOriginalPersistent = 1u << 3;
		static constexpr std::uint8_t kMetaWatched = 1u << 4;

		[[nodiscard]] bool HasEnableParent() const noexcept { return (metaFlags & kMetaHasEnableParent) != 0; }
		[[nodiscard]] bool HasEnableChildren() const noexcept { return (metaFlags & kMetaHasEnableChildren) != 0; }
		[[nodiscard]] bool HasPersistentFlag() const noexcept { return (metaFlags & kMetaPersistentFlag) != 0; }
		[[nodiscard]] bool HasRefOriginalPersistent() const noexcept { return (metaFlags & kMetaRefOriginalPersistent) != 0; }
		[[nodiscard]] bool IsWatched() const noexcept { return (metaFlags & kMetaWatched) != 0; }
		[[nodiscard]] bool InitialDisabled() const noexcept { return (initialFormFlags & 0x800u) != 0; }
	};

	class Baseline
	{
	public:
		// Builds the immutable baseline once on SKSE kDataLoaded.
		// Never clears or recaptures on main menu / revert / load.
		static void BuildOnce();

		// Lock-free, allocation-free lookup safe for hot paths inside Revert.
		[[nodiscard]] static const BaselineEntry* Find(RE::FormID a_formID) noexcept;
		[[nodiscard]] static bool                 IsWatched(RE::FormID a_formID) noexcept;
		[[nodiscard]] static bool                 IsBuilt() noexcept;

		// Read-only list of resolved watched FormIDs for PostLoadGame sampling.
		[[nodiscard]] static const std::vector<RE::FormID>& GetWatchedFormIDs() noexcept;
	};
}
