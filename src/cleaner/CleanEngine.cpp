#include "cleaner/CleanEngine.hpp"

#include "core/Application.hpp"
#include "platform/Filesystem.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

CleanResult CleanEngine::removeDirectory(const fs::path& path)
{
    CleanResult result;
    result.success = Filesystem::removeDirectory(path, &result.error);
    return result;
}

namespace {
std::string safeName(std::string value)
{
    std::replace_if(value.begin(), value.end(), [](unsigned char c) {
        return !(std::isalnum(c) || c == '-' || c == '_' || c == '.');
    }, '_');
    return value.empty() ? "cache" : value;
}

CleanupManifestEntry* findEntry(CleanupManifest& manifest, const std::string& cache, const fs::path& path)
{
    const auto match = std::find_if(manifest.entries.begin(), manifest.entries.end(), [&](const auto& entry) {
        return entry.cache == cache && entry.originalPath == path.string();
    });
    if (match != manifest.entries.end()) return &*match;
    manifest.entries.push_back({});
    auto& entry = manifest.entries.back();
    entry.cache = cache;
    entry.originalPath = path.string();
    return &entry;
}
}

CleanResult CleanEngine::quarantineDirectory(const fs::path& path,
                                             const std::string& cache,
                                             CleanupManifest& manifest)
{
    CleanResult result;
    result.operationId = manifest.operationId;
    std::string validationError;
    if (!Filesystem::validateCleanupPath(path, path, &validationError))
    {
        result.error = validationError;
        result.warnings.push_back(validationError);
        return result;
    }
    const auto summary = Filesystem::inspectDirectory(path);
    const auto quarantine = cleanupDataDirectory() / "quarantine" / manifest.operationId / safeName(cache);
    std::error_code ec;
    fs::create_directories(quarantine.parent_path(), ec);
    if (ec) { result.error = "unable to create quarantine: " + ec.message(); return result; }
    fs::rename(path, quarantine, ec);
    if (ec)
    {
        result.error = "unable to quarantine cache: " + ec.message();
        result.warnings.push_back("The cache was not removed.");
        return result;
    }
    auto* entry = findEntry(manifest, cache, path);
    entry->quarantinePath = quarantine.string();
    entry->bytes = summary.bytes;
    entry->files = summary.files;
    entry->executionEligible = true;
    entry->completed = true;
    entry->recoverable = true;
    entry->status = "completed";
    result.success = true;
    result.recoverable = true;
    result.bytesRemoved = summary.bytes;
    result.filesRemoved = summary.files;
    return result;
}

CleanResult CleanEngine::removeStaleFiles(const fs::path& path, uint64_t staleSeconds, uint64_t targetBytes)
{
    CleanResult result;
    std::string validationError;
    if (!Filesystem::validateCleanupPath(path, path, &validationError))
    {
        result.success = false;
        result.error = validationError;
        return result;
    }

    const auto now = fs::file_time_type::clock::now();
    const auto threshold = std::chrono::seconds(staleSeconds);

    try
    {
        for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied), end; it != end; ++it)
        {
            if (Application::isInterrupted())
            {
                result.error = "cleanup interrupted";
                break;
            }
            std::error_code entryEc;
            if (!it->is_regular_file(entryEc) || entryEc || it->is_symlink(entryEc) || entryEc)
                continue;

            const auto modified = it->last_write_time(entryEc);
            if (entryEc)
            {
                if (result.error.empty()) result.error = entryEc.message();
                continue;
            }
            if (now - modified < threshold)
                continue;

            const uint64_t bytes = static_cast<uint64_t>(it->file_size(entryEc));
            if (entryEc)
            {
                if (result.error.empty()) result.error = entryEc.message();
                continue;
            }
            if (targetBytes > 0 && bytes > targetBytes - result.bytesRemoved)
                continue;

            std::error_code ec;
            if (fs::remove(it->path(), ec))
            {
                result.bytesRemoved += bytes;
                ++result.filesRemoved;
            }
            else if (result.error.empty() && ec)
            {
                result.error = ec.message();
            }

            if (targetBytes > 0 && result.bytesRemoved >= targetBytes)
                break;
        }

        result.success = result.error.empty();
    }
    catch (const fs::filesystem_error& error)
    {
        result.error = error.what();
        result.success = false;
    }

    return result;
}

CleanResult CleanEngine::quarantineStaleFiles(const fs::path& path,
                                              uint64_t staleSeconds,
                                              uint64_t targetBytes,
                                              const std::string& cache,
                                              CleanupManifest& manifest)
{
    CleanResult result;
    result.operationId = manifest.operationId;
    std::string validationError;
    if (!Filesystem::validateCleanupPath(path, path, &validationError))
    {
        result.error = validationError;
        result.warnings.push_back(validationError);
        return result;
    }
    const auto quarantineRoot = cleanupDataDirectory() / "quarantine" / manifest.operationId / safeName(cache);
    const auto now = fs::file_time_type::clock::now();
    const auto threshold = std::chrono::seconds(staleSeconds);
    std::error_code ec;
    fs::create_directories(quarantineRoot, ec);
    if (ec) { result.error = "unable to create quarantine: " + ec.message(); return result; }

    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec))
    {
        if (Application::isInterrupted())
        {
            result.error = "cleanup interrupted";
            break;
        }
        if (ec) { result.error = ec.message(); break; }
        const auto current = it->path();
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc) || entryEc || it->is_symlink(entryEc) || entryEc)
            continue;
        const auto modified = it->last_write_time(entryEc);
        if (entryEc || now - modified < threshold) continue;
        const uint64_t bytes = static_cast<uint64_t>(it->file_size(entryEc));
        if (entryEc || (targetBytes > 0 && (result.bytesRemoved > targetBytes || bytes > targetBytes - result.bytesRemoved)))
            continue;
        const auto relative = fs::relative(current, path, entryEc);
        if (entryEc) { result.error = "unable to calculate relative quarantine path"; break; }
        const auto destination = quarantineRoot / relative;
        fs::create_directories(destination.parent_path(), ec);
        if (ec) { result.error = "unable to create quarantine parent: " + ec.message(); break; }
        fs::rename(current, destination, ec);
        if (ec) { result.error = "unable to quarantine stale file: " + ec.message(); break; }
        auto* entry = findEntry(manifest, cache, current);
        entry->quarantinePath = destination.string();
        entry->bytes = bytes;
        entry->files = 1;
        entry->executionEligible = true;
        entry->completed = true;
        entry->recoverable = true;
        entry->status = "completed";
        result.bytesRemoved += bytes;
        ++result.filesRemoved;
        if (targetBytes > 0 && result.bytesRemoved >= targetBytes) break;
    }
    result.success = result.error.empty() && result.filesRemoved > 0;
    result.recoverable = result.filesRemoved > 0;
    if (result.filesRemoved == 0 && result.error.empty()) result.error = "no stale files were eligible";
    return result;
}
