#pragma once

namespace SaveFix
{
	struct WatchedFormSpec
	{
		std::string pluginName;  // empty => raw runtime FormID
		RE::FormID  formID = 0;  // local ID if pluginName non-empty, else runtime ID
	};

	struct Config
	{
		static constexpr std::uint32_t kAllowedRefFormFlagsMask = 0x00912860u;
		static constexpr std::uint32_t kAllowedNonRefFormFlagsMask = 0x00010860u;
		static constexpr std::uint16_t kAllowedInGameFlagsMask = 0x003Fu;
		static constexpr std::uint32_t kDisabledFlag = 0x00000800u;

		bool          enableWrite = false;
		bool          writeBeforeOriginal = false;
		bool          includeREFR = false;
		bool          skipWithEnableParentOrChildren = true;
		bool          requirePersistentMatch = true;
		bool          logOnlyCandidatesOrWatched = true;
		std::uint32_t formFlagsRevertMask = kDisabledFlag;
		std::uint16_t inGameFlagsRevertMask = 0;

		std::vector<WatchedFormSpec> watchedSpecs;

		static Config Load();
	};

	const Config& GetConfig();
	void          SetConfig(Config a_config);
}
