#pragma once

#include "core/Config.hpp"
#include "scanner/ScanResult.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

enum class ScanMode
{
    full,
    incremental,
    noCache
};

struct ScanOptions
{
    ScanMode mode = ScanMode::full;
    std::size_t workerCount = 0;
};

struct ScanMetrics
{
    uint64_t durationMilliseconds = 0;
    uint64_t filesVisited = 0;
    uint64_t directoriesVisited = 0;
    uint64_t bytesInspected = 0;
    uint64_t filesystemErrors = 0;
    uint64_t metadataHits = 0;
    uint64_t metadataMisses = 0;
    uint64_t addedEntries = 0;
    uint64_t modifiedEntries = 0;
    uint64_t deletedEntries = 0;
    uint64_t renamedEntries = 0;
    std::size_t cachesScanned = 0;
    std::size_t workerCount = 0;
    std::vector<std::pair<std::string, uint64_t>> categoryMilliseconds;
    std::vector<std::pair<std::string, uint64_t>> slowestCaches;
};

class ScannerEngine
{
public:
    std::vector<ScanResult> scan(
        const std::vector<std::string>& filters = {},
        const AppConfig& config = {}
    );

    std::vector<ScanResult> scan(const std::vector<std::string>& filters,
                                 const AppConfig& config,
                                 const ScanOptions& options);
    const ScanMetrics& lastMetrics() const;

private:
    ScanMetrics metrics_;
};
