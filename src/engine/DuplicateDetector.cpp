#include "engine/DuplicateDetector.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <map>
#include <limits>
#include <set>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace {
namespace fs = std::filesystem;

struct FileRecord { fs::path path; uint64_t size = 0; std::string identity; };

uint64_t saturatingAdd(uint64_t lhs, uint64_t rhs)
{
    return rhs > std::numeric_limits<uint64_t>::max() - lhs ? std::numeric_limits<uint64_t>::max() : lhs + rhs;
}

uint64_t saturatingMultiply(uint64_t lhs, uint64_t rhs)
{
    return lhs != 0 && rhs > std::numeric_limits<uint64_t>::max() / lhs
        ? std::numeric_limits<uint64_t>::max() : lhs * rhs;
}

std::string identityFor(const fs::path& path)
{
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION information{};
    std::string identity;
    if (GetFileInformationByHandle(handle, &information))
        identity = std::to_string(information.dwVolumeSerialNumber) + ":" +
            std::to_string((static_cast<uint64_t>(information.nFileIndexHigh) << 32) | information.nFileIndexLow);
    CloseHandle(handle);
    return identity;
#else
    struct stat information{};
    if (::stat(path.c_str(), &information) != 0) return {};
    return std::to_string(static_cast<uint64_t>(information.st_dev)) + ":" +
        std::to_string(static_cast<uint64_t>(information.st_ino));
#endif
}

void updateHash(uint64_t& first, uint64_t& second, const char* data, std::size_t count)
{
    constexpr uint64_t firstPrime = 1099511628211ULL;
    constexpr uint64_t secondPrime = 14029467366897019727ULL;
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto byte = static_cast<unsigned char>(data[index]);
        first = (first ^ byte) * firstPrime;
        second = (second ^ (byte + 0x9d)) * secondPrime;
    }
}

std::string hashFile(const FileRecord& file, DuplicateHashStrategy strategy, uint64_t quickBytes,
                     uint64_t& inspected, bool& verified)
{
    if (strategy == DuplicateHashStrategy::none) return {};
    strategy = strategy == DuplicateHashStrategy::automatic
        ? (file.size <= 256ULL * 1024ULL * 1024ULL ? DuplicateHashStrategy::full : DuplicateHashStrategy::quick)
        : strategy;
    std::ifstream input(file.path, std::ios::binary);
    if (!input) return {};
    uint64_t first = 1469598103934665603ULL;
    uint64_t second = 7809847782465536322ULL;
    std::array<char, 1024 * 1024> buffer{};
    if (strategy == DuplicateHashStrategy::full)
    {
        while (input)
        {
            input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            const auto count = static_cast<std::size_t>(input.gcount());
            if (count == 0) break;
            updateHash(first, second, buffer.data(), count);
            inspected += count;
        }
        verified = true;
    }
    else
    {
        const uint64_t sample = std::min<uint64_t>(quickBytes, file.size);
        input.read(buffer.data(), static_cast<std::streamsize>(sample));
        const auto firstCount = static_cast<std::size_t>(input.gcount());
        updateHash(first, second, buffer.data(), firstCount);
        inspected += firstCount;
        if (file.size > sample)
        {
            input.clear();
            input.seekg(static_cast<std::streamoff>(file.size - sample));
            input.read(buffer.data(), static_cast<std::streamsize>(sample));
            const auto lastCount = static_cast<std::size_t>(input.gcount());
            updateHash(first, second, buffer.data(), lastCount);
            inspected += lastCount;
        }
    }
    std::ostringstream output;
    output << std::hex << first << '-' << second;
    return output.str();
}

DuplicateScanReport scanRoots(const std::vector<fs::path>& roots, const DuplicateScanOptions& options)
{
    const auto started = std::chrono::steady_clock::now();
    std::map<uint64_t, std::vector<FileRecord>> bySize;
    std::set<std::string> seenIdentities;
    DuplicateScanReport report;
    for (const auto& root : roots)
    {
        std::error_code ec;
        if (!fs::is_directory(root, ec))
        {
            if (ec) ++report.filesystemErrors;
            continue;
        }
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
        {
            if (ec)
            {
                ++report.filesystemErrors;
                ec.clear();
                continue;
            }
            std::error_code entryEc;
            if (!it->is_regular_file(entryEc) || entryEc) continue;
            const uint64_t size = static_cast<uint64_t>(it->file_size(entryEc));
            if (entryEc) { ++report.filesystemErrors; continue; }
            ++report.filesConsidered;
            report.bytesConsidered = saturatingAdd(report.bytesConsidered, size);
            if (size == 0) continue;
            FileRecord record{it->path(), size, identityFor(it->path())};
            if (!record.identity.empty() && !seenIdentities.insert(record.identity).second)
            {
                ++report.hardLinkedFilesExcluded;
                continue;
            }
            bySize[size].push_back(std::move(record));
        }
    }

    for (auto& [size, files] : bySize)
    {
        if (files.size() < options.minimumGroupSize) continue;
        std::map<std::string, DuplicateGroup> byHash;
        for (const auto& file : files)
        {
            bool verified = false;
            const auto hash = hashFile(file, options.hashStrategy, options.quickHashBytes, report.bytesInspected, verified);
            if (options.hashStrategy != DuplicateHashStrategy::none && hash.empty())
            {
                ++report.filesystemErrors;
                continue;
            }
            auto& group = byHash[hash];
            group.size = size;
            group.hash = hash;
            group.hashVerified = group.hashVerified || verified;
            group.files.push_back(file.path);
        }
        for (auto& [hash, group] : byHash)
        {
            if (group.files.size() < options.minimumGroupSize) continue;
            group.reclaimableBytes = saturatingMultiply(size, static_cast<uint64_t>(group.files.size() - 1));
            report.groups.push_back(std::move(group));
        }
    }
    std::stable_sort(report.groups.begin(), report.groups.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.reclaimableBytes != rhs.reclaimableBytes) return lhs.reclaimableBytes > rhs.reclaimableBytes;
        if (lhs.size != rhs.size) return lhs.size > rhs.size;
        return lhs.files.front().generic_string() < rhs.files.front().generic_string();
    });
    report.durationMilliseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count());
    return report;
}
}

std::vector<DuplicateGroup> findDuplicateCandidates(const std::filesystem::path& root, std::size_t minimumGroupSize)
{
    DuplicateScanOptions options;
    options.minimumGroupSize = minimumGroupSize;
    return scanRoots({root}, options).groups;
}

DuplicateScanReport findDuplicateCandidates(const std::vector<std::filesystem::path>& roots,
                                            const DuplicateScanOptions& options)
{
    return scanRoots(roots, options);
}
