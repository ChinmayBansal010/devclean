#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "engine/CleanupManifest.hpp"

struct CleanResult
{
    bool success = false;
    std::string error;
    uint64_t bytesRemoved = 0;
    uint64_t filesRemoved = 0;
    bool recoverable = false;
    std::string operationId;
    std::vector<std::string> warnings;
};

class CleanEngine
{
public:
    CleanResult removeDirectory(const std::filesystem::path& path);
    CleanResult removeStaleFiles(const std::filesystem::path& path, uint64_t staleSeconds, uint64_t targetBytes = 0);
    CleanResult quarantineDirectory(const std::filesystem::path& path,
                                    const std::string& cache,
                                    CleanupManifest& manifest);
    CleanResult quarantineStaleFiles(const std::filesystem::path& path,
                                     uint64_t staleSeconds,
                                     uint64_t targetBytes,
                                     const std::string& cache,
                                     CleanupManifest& manifest);
};
