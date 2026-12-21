#pragma once

#include <optional>
#include <unordered_map>
#include <atomic>
#include <cstdint>

namespace RevertFlags {
    struct FlagStorageEntry {
        std::uint32_t initialFormFlags = 0;
        std::uint16_t initialInGameFlags = 0;
    };

    class FlagStorage {
    private:
        // This class is responsible for storing and managing flags associated with various entities in the system.
        // K: FormID, V: Flags
        inline static std::unordered_map<std::uint32_t, FlagStorageEntry> InternalStorage{};
        inline static std::atomic<bool> IsInitialized{false};

    public:
        // Deleted constructor to prevent instantiation of this class.
        FlagStorage() = delete;
        FlagStorage(const FlagStorage&) = delete;
        FlagStorage& operator=(const FlagStorage&) = delete;
        FlagStorage(FlagStorage&&) = delete;
        FlagStorage& operator=(FlagStorage&&) = delete;

        // Initializes the flag storage system.
        static void BackupFlags();
        static bool IsFlagStorageInitialized();
        static std::optional<FlagStorageEntry> GetFlagStorageEntry(std::uint32_t formID);
    };
}