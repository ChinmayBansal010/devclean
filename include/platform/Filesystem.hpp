#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

class Filesystem
{
public:
    struct EntryMetadata
    {
        std::string relativePath;
        uint64_t bytes = 0;
        uint64_t modifiedTicks = 0;
        uint64_t identityA = 0;
        uint64_t identityB = 0;
        bool directory = false;
    };

    struct DirectorySummary
    {
        bool exists = false;
        bool success = true;
        uint64_t bytes = 0;
        uint64_t files = 0;
        uint64_t directories = 0;
        uint64_t brokenSymlinks = 0;
        std::map<std::string, uint64_t> fileTypeBytes;
        std::vector<EntryMetadata> entries;
        uint64_t entriesVisited = 0;
        uint64_t filesystemErrors = 0;
        std::string error;
    };

    static bool exists(const std::filesystem::path& path);
    static DirectorySummary inspectDirectory(const std::filesystem::path& path);
    static uint64_t directorySize(const std::filesystem::path& path);
    static bool removeDirectory(const std::filesystem::path& path, std::string* error = nullptr);
    static bool validateCleanupPath(const std::filesystem::path& path,
                                    const std::filesystem::path& authorizedRoot,
                                    std::string* error = nullptr);
    static std::filesystem::file_time_type lastModified(const std::filesystem::path& path);
    static uint64_t fileCount(const std::filesystem::path& path);
    static uint64_t directoryCount(const std::filesystem::path& path);
    static std::filesystem::path weaklyCanonical(const std::filesystem::path& path);
    static bool isProtectedPath(const std::filesystem::path& path);
    static bool isConservativeFilesystem(const std::filesystem::path& path);
};
