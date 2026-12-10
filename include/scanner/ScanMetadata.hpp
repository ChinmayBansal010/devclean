#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

struct ScanEntryMetadata
{
    std::string relativePath;
    uint64_t bytes = 0;
    uint64_t modifiedTicks = 0;
    uint64_t identityA = 0;
    uint64_t identityB = 0;
    bool directory = false;
};

struct CachedScanMetadata
{
    std::string cacheName;
    std::string rootPath;
    bool complete = false;
    uint64_t bytes = 0;
    uint64_t files = 0;
    uint64_t directories = 0;
    std::map<std::string, uint64_t> fileTypeBytes;
    std::vector<ScanEntryMetadata> entries;
};

class ScanMetadataStore
{
public:
    static bool load(const std::string& cacheName,
                     const std::filesystem::path& root,
                     CachedScanMetadata& metadata,
                     std::string* error = nullptr);
    static bool save(const CachedScanMetadata& metadata, std::string* error = nullptr);
    static void clear();
    static std::filesystem::path directory();
};
