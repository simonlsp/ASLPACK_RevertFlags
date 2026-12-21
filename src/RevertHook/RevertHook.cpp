#include "RevertHook.h"
#include <mutex>
#include <format>
#include <MinHook.h>
#include <RE/Skyrim.h>
#include <REL/Relocation.h>

namespace RevertFlags
{
	void RevertHook::RevertDetour(RE::TESObjectREFR* a_this, RE::BGSLoadFormBuffer* a_buf) {
		OriginalRevertFunction(a_this, a_buf);
		OnPostRevert(a_this, a_buf);
	}

	auto RevertHook::ResolveRevertAddress() -> std::expected<std::uintptr_t, std::string> {
		REL::Relocation<std::uintptr_t> ObjRefrVTable{ RE::VTABLE_TESObjectREFR[0] };
		// Get the address of the vtable for TESObjectREFR
		const auto ObjRefrVTableAddress = ObjRefrVTable.address();
		if (ObjRefrVTableAddress == 0) [[unlikely]] return std::unexpected("Failed to resolve VTABLE_TESObjectREFR[0].");
		// Get the address of the revert function
		const auto RevertFuncAddr = *reinterpret_cast<const std::uintptr_t*>(ObjRefrVTableAddress + kRevertVTableSlot * sizeof(std::uintptr_t));
		if (RevertFuncAddr == 0) [[unlikely]] return std::unexpected(std::format("VTABLE_TESObjectREFR[0] slot 0x{:X} is null.", kRevertVTableSlot));
		const auto textSeg = REL::Module::get().segment(REL::Segment::textx);
		const auto textStart = textSeg.address();
		const auto textEnd = textStart + textSeg.size();
		if (RevertFuncAddr < textStart || RevertFuncAddr >= textEnd) {
			return std::unexpected(std::format("TESObjectREFR::Revert (0x{:016X}) is outside .text [0x{:016X}, 0x{:016X}]; refusing to hook.", RevertFuncAddr, textStart, textEnd));
		}
		return RevertFuncAddr;
	}

	auto RevertHook::Install() -> std::expected<void, std::string> {
		if (RevertHook::IsInstalled()) [[unlikely]] return {};
		{
			// Ensure thread-safe installation
			static std::mutex HookInstallMutex;
			std::lock_guard<std::mutex> lock(HookInstallMutex);
			if (RevertHook::IsInstalled()) [[unlikely]] return {};
			// Acquire the address of TESObjectREFR::Revert from the vtable
			const auto RevertFuncAddrQuery = RevertHook::ResolveRevertAddress();
			if (!RevertFuncAddrQuery) [[unlikely]] {
				return std::unexpected("Failed to resolve TESObjectREFR::Revert address, Reason: \n" + RevertFuncAddrQuery.error());
			}
			const auto RevertFuncAddr = RevertFuncAddrQuery.value();
			// Initialize MinHook
			const auto InitMiniHookResult = ::MH_Initialize();
			if (InitMiniHookResult != MH_OK && InitMiniHookResult != MH_ERROR_ALREADY_INITIALIZED) [[unlikely]] {
				return std::unexpected("MinHook failed to initialize: MH_Initialize returned: \n" + std::string(::MH_StatusToString(InitMiniHookResult)));
			}
			// Create a hook for TESObjectREFR::Revert
			auto* RevertFuncPtr = reinterpret_cast<void*>(RevertFuncAddr);
			void* OriginalFuncPtr = nullptr;
			const auto CreateHookResult = ::MH_CreateHook(RevertFuncPtr, reinterpret_cast<void*>(&RevertDetour), &OriginalFuncPtr);
			if (CreateHookResult != MH_OK) [[unlikely]] {
				return std::unexpected("MinHook failed to create the hook: MH_CreateHook returned: \n" + std::string(::MH_StatusToString(CreateHookResult)));
			}
			// Store the original function pointer for using inside the detour
			RevertHook::OriginalRevertFunction = reinterpret_cast<RevertFn>(OriginalFuncPtr);
			// Enable the hook
			const auto EnableHookResult = ::MH_EnableHook(RevertFuncPtr);
			if (EnableHookResult != MH_OK) [[unlikely]] {
				::MH_RemoveHook(RevertFuncPtr);
				RevertHook::OriginalRevertFunction = nullptr;
				return std::unexpected("MinHook failed to enable the hook: MH_EnableHook returned: \n" + std::string(::MH_StatusToString(EnableHookResult)));
			}
			// Mark the hook as installed
			HookInstalled.store(true, std::memory_order_release);
			return {};
		}
	}

	bool RevertHook::IsInstalled()
	{
		return HookInstalled.load();
	}

	void RevertHook::ReportRevertHookStats()
	{
		std::string ReportMessage = "RevertHook Statistics:\n";
		ReportMessage += "Invalid Reference Count: " + std::to_string(RevertHook::InvalidRefCount.load(std::memory_order_relaxed)) + "\n";
		ReportMessage += "Not Changed Count: " + std::to_string(RevertHook::NotChangedCount.load(std::memory_order_relaxed)) + "\n";
		ReportMessage += "Fully Reverted Count: " + std::to_string(RevertHook::FullyRevertedCount.load(std::memory_order_relaxed)) + "\n";
		ReportMessage += "Flag Not Implemented Count: " + std::to_string(RevertHook::FlagNotImplementedCount.load(std::memory_order_relaxed)) + "\n";
		SKSE::log::info("{}", ReportMessage);
	}

	void RevertHook::ResetRevertHookStats()
	{
		RevertHook::InvalidRefCount.store(0, std::memory_order_relaxed);
		RevertHook::NotChangedCount.store(0, std::memory_order_relaxed);
		RevertHook::FullyRevertedCount.store(0, std::memory_order_relaxed);
		RevertHook::FlagNotImplementedCount.store(0, std::memory_order_relaxed);
	}
}
