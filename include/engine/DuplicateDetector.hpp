#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

enum class DuplicateHashStrategy
{
    none,
    quick,
    full,
    automatic
};

struct DuplicateScanOptions
{
    DuplicateHashStrategy hashStrategy = DuplicateHashStrategy::automatic;
    std::size_t minimumGroupSize = 2;
    uint64_t quickHashBytes = 64ULL * 1024ULL;
};

struct DuplicateGroup
{
    uint64_t size = 0;
    std::vector<std::filesystem::path> files;
    uint64_t reclaimableBytes = 0;
    std::string hash;
    std::size_t hardLinkCount = 0;
    bool hashVerified = false;
};

struct DuplicateScanReport
{
    std::vector<DuplicateGroup> groups;
    uint64_t filesConsidered = 0;
    uint64_t bytesConsidered = 0;
    uint64_t filesystemErrors = 0;
    uint64_t hardLinkedFilesExcluded = 0;
    uint64_t bytesInspected = 0;
    uint64_t durationMilliseconds = 0;
    bool modifiesFilesystem = false;
};

std::vector<DuplicateGroup> findDuplicateCandidates(const std::filesystem::path& root,
                                                     std::size_t minimumGroupSize = 2);

DuplicateScanReport findDuplicateCandidates(const std::vector<std::filesystem::path>& roots,
                                            const DuplicateScanOptions& options = {});
