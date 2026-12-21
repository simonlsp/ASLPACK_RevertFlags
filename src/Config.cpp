#include "Config.h"

#include <Windows.h>

namespace SaveFix
{
	namespace
	{
		Config g_config{};

		std::string Trim(std::string_view a_str)
		{
			while (!a_str.empty() && std::isspace(static_cast<unsigned char>(a_str.front()))) {
				a_str.remove_prefix(1);
			}
			while (!a_str.empty() && std::isspace(static_cast<unsigned char>(a_str.back()))) {
				a_str.remove_suffix(1);
			}
			return std::string{ a_str };
		}

		std::wstring GetIniPath()
		{
			std::filesystem::path path = "Data/SKSE/Plugins/ASLPACK_SkyrimSaveFix.ini";
			return path.wstring();
		}

		std::string ReadString(const wchar_t* a_section, const wchar_t* a_key, const wchar_t* a_default, const std::wstring& a_path)
		{
			std::array<wchar_t, 4096> buf{};
			const auto                len = ::GetPrivateProfileStringW(
                a_section,
                a_key,
                a_default,
                buf.data(),
                static_cast<DWORD>(buf.size()),
                a_path.c_str());

			if (len == 0) {
				return {};
			}

			const int utf8Len = ::WideCharToMultiByte(CP_UTF8, 0, buf.data(), static_cast<int>(len), nullptr, 0, nullptr, nullptr);
			if (utf8Len <= 0) {
				return {};
			}

			std::string result(static_cast<std::size_t>(utf8Len), '\0');
			::WideCharToMultiByte(CP_UTF8, 0, buf.data(), static_cast<int>(len), result.data(), utf8Len, nullptr, nullptr);
			return result;
		}

		bool ReadBool(const wchar_t* a_section, const wchar_t* a_key, bool a_default, const std::wstring& a_path)
		{
			const std::string value = Trim(ReadString(a_section, a_key, a_default ? L"true" : L"false", a_path));
			if (value.empty()) {
				return a_default;
			}
			std::string lower = value;
			std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char a_ch) {
				return static_cast<char>(std::tolower(a_ch));
			});
			if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") {
				return true;
			}
			if (lower == "0" || lower == "false" || lower == "no" || lower == "off") {
				return false;
			}
			return a_default;
		}

		std::uint32_t ReadUInt32(const wchar_t* a_section, const wchar_t* a_key, std::uint32_t a_default, const std::wstring& a_path)
		{
			const std::string value = Trim(ReadString(a_section, a_key, L"", a_path));
			if (value.empty()) {
				return a_default;
			}
			char*               end = nullptr;
			const unsigned long parsed = std::strtoul(value.c_str(), &end, 0);
			if (end == value.c_str()) {
				return a_default;
			}
			return static_cast<std::uint32_t>(parsed);
		}

		std::vector<WatchedFormSpec> ParseWatchedForms(std::string_view a_raw)
		{
			std::vector<WatchedFormSpec> out;
			std::size_t                  pos = 0;
			while (pos <= a_raw.size()) {
				const auto comma = a_raw.find(',', pos);
				const auto token = Trim(a_raw.substr(pos, comma == std::string_view::npos ? a_raw.size() - pos : comma - pos));
				if (!token.empty()) {
					const auto colon = token.find(':');
					if (colon != std::string::npos) {
						const std::string plugin = Trim(token.substr(0, colon));
						const std::string idStr = Trim(token.substr(colon + 1));
						char*             end = nullptr;
						const auto        id = static_cast<RE::FormID>(std::strtoul(idStr.c_str(), &end, 0));
						if (!plugin.empty() && end != idStr.c_str()) {
							out.push_back(WatchedFormSpec{ plugin, id });
						}
					} else {
						char*      end = nullptr;
						const auto id = static_cast<RE::FormID>(std::strtoul(token.c_str(), &end, 0));
						if (end != token.c_str() && id != 0) {
							out.push_back(WatchedFormSpec{ {}, id });
						}
					}
				}
				if (comma == std::string_view::npos) {
					break;
				}
				pos = comma + 1;
			}
			return out;
		}
	}

	Config Config::Load()
	{
		Config             cfg{};
		const std::wstring path = GetIniPath();
		const bool         exists = std::filesystem::exists(path);

		if (exists) {
			cfg.enableWrite = ReadBool(L"General", L"bEnableWrite", cfg.enableWrite, path);
			cfg.writeBeforeOriginal = ReadBool(L"General", L"bWriteBeforeOriginal", cfg.writeBeforeOriginal, path);
			cfg.includeREFR = ReadBool(L"General", L"bIncludeREFR", cfg.includeREFR, path);
			cfg.skipWithEnableParentOrChildren = ReadBool(L"General", L"bSkipWithEnableParentOrChildren", cfg.skipWithEnableParentOrChildren, path);
			cfg.requirePersistentMatch = ReadBool(L"General", L"bRequirePersistentMatch", cfg.requirePersistentMatch, path);
			cfg.formFlagsRevertMask = ReadUInt32(L"General", L"uFormFlagsRevertMask", cfg.formFlagsRevertMask, path) & kAllowedRefFormFlagsMask;
			cfg.inGameFlagsRevertMask = static_cast<std::uint16_t>(
				ReadUInt32(L"General", L"uInGameFlagsRevertMask", cfg.inGameFlagsRevertMask, path) & kAllowedInGameFlagsMask);
			cfg.logOnlyCandidatesOrWatched = ReadBool(L"Logging", L"bLogOnlyCandidatesOrWatched", cfg.logOnlyCandidatesOrWatched, path);
			cfg.watchedSpecs = ParseWatchedForms(ReadString(L"Logging", L"sWatchedForms", L"", path));
		} else {
			cfg.watchedSpecs.push_back(WatchedFormSpec{ "ASLPACK_EP2_InstituteForce.esp", 0x000A01u });
		}

		logger::info(
			"Config loaded (exists={}): enableWrite={}, writeBefore={}, includeREFR={}, skipParentChild={}, requirePersistMatch={}, formMask=0x{:08X}, inGameMask=0x{:04X}, logOnlyCandOrWatch={}, watchedSpecs={}",
			exists,
			cfg.enableWrite,
			cfg.writeBeforeOriginal,
			cfg.includeREFR,
			cfg.skipWithEnableParentOrChildren,
			cfg.requirePersistentMatch,
			cfg.formFlagsRevertMask,
			cfg.inGameFlagsRevertMask,
			cfg.logOnlyCandidatesOrWatched,
			cfg.watchedSpecs.size());

		return cfg;
	}

	const Config& GetConfig()
	{
		return g_config;
	}

	void SetConfig(Config a_config)
	{
		g_config = std::move(a_config);
	}
}
