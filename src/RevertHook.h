#pragma once

namespace SaveFix
{
	class RevertHook
	{
	public:
		// Resolves TESObjectREFR::Revert cross-version via VTABLE_TESObjectREFR[0] slot 0x12
		// and installs a function-body detour using MinHook.
		static bool Install();
		static bool IsInstalled() noexcept;
	};
}
