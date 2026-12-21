#pragma once

#include <cstdint>

// Forward declarations
namespace RE
{
	class TESObjectREFR;
}

namespace RevertFlags
{
	enum class RevertResult : std::uint8_t
	{
		INVALID_REFERENCE,
		NOT_CHANGED,
		FULLY_REVERTED,
        FLAG_NOT_IMPLEMENTED,
	};

	RevertResult FlagRevert(RE::TESObjectREFR* TargetRef, std::uint32_t FormFlags, std::uint16_t InGameFlags);
}
