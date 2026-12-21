#pragma once

#include <string>
#include <atomic>
#include <cstdint>
#include <expected>

namespace RE
{
	class BGSLoadFormBuffer;
	class TESObjectREFR;
}

namespace RevertFlags
{
	class RevertHook
	{
	private:
		using RevertFn = void (*)(RE::TESObjectREFR*, RE::BGSLoadFormBuffer*);

		inline static std::atomic<std::uint32_t> InvalidRefCount{0};
		inline static std::atomic<std::uint32_t> NotChangedCount{0};
		inline static std::atomic<std::uint32_t> FullyRevertedCount{0};
		inline static std::atomic<std::uint32_t> FlagNotImplementedCount{0};

		/// Revert is the 0x12 (18, 0-based) virtual function in the TESObjectREFR vtable (0x12)
		static constexpr std::size_t kRevertVTableSlot = 0x12;  
		// The original function pointer for TESObjectREFR::Revert
		inline static RevertFn OriginalRevertFunction = nullptr;
		inline static std::atomic<bool> HookInstalled{ false };

		// Implemented by the caller; invoked immediately after the original TESObjectREFR::Revert returns.
		static void OnPostRevert(RE::TESObjectREFR* a_this, RE::BGSLoadFormBuffer* a_buf);

		static void RevertDetour(RE::TESObjectREFR* a_this, RE::BGSLoadFormBuffer* a_buf);
		static std::expected<std::uintptr_t, std::string> ResolveRevertAddress();

	public:
		RevertHook() = delete;
		RevertHook(const RevertHook&) = delete;
		RevertHook& operator=(const RevertHook&) = delete;
		RevertHook(RevertHook&&) = delete;
		RevertHook& operator=(RevertHook&&) = delete;

		// Installs a MinHook detour on TESObjectREFR::Revert (vtable slot 0x12).
		static std::expected<void, std::string> Install();
		static bool IsInstalled();
		static void ReportRevertHookStats();
		static void ResetRevertHookStats();
	};
}
