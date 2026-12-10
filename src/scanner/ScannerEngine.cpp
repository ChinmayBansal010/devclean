#include "scanner/ScannerEngine.hpp"

#include "core/Application.hpp"
#include "core/ScanHistory.hpp"
#include "platform/Filesystem.hpp"
#include "platform/ToolDetector.hpp"
#include "scanner/CacheRegistry.hpp"
#include "scanner/PluginLoader.hpp"
#include "scanner/ScanMetadata.hpp"
#include "utils/StringUtils.hpp"
#include "utils/ThreadPool.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <thread>
#include <utility>

namespace {
namespace fs = std::filesystem;

bool matchesQuery(const ScanResult& result, const std::string& query)
{
    const std::string normalized = StringUtils::lower(query);
    if (normalized.empty()) return true;
    if (StringUtils::lower(result.name).find(normalized) != std::string::npos) return true;
    return std::any_of(result.aliases.begin(), result.aliases.end(), [&](const auto& alias) {
        return StringUtils::lower(alias).find(normalized) != std::string::npos;
    });
}

fs::path expandUserPath(std::string value)
{
    if (value.empty()) return {};
    if (value.size() > 1 && value[0] == '~' && (value[1] == '/' || value[1] == '\\'))
        if (const char* home = std::getenv("HOME")) value.replace(0, 1, home);
    return fs::path(value).lexically_normal();
}

fs::path environmentPathSuffix(const std::string& envVar)
{
    if (envVar == "CARGO_HOME") return "registry";
    if (envVar == "RUSTUP_HOME") return "toolchains";
    if (envVar == "GRADLE_USER_HOME") return "caches";
    if (envVar == "CONAN_USER_HOME") return "p";
    if (envVar == "VCPKG_ROOT") return "downloads";
    if (envVar == "XDG_CACHE_HOME") return "pacman";
    return {};
}

fs::path resolveConfiguredPath(const CacheDefinition& cache)
{
    for (const auto& envVar : cache.environmentVariables)
    {
        const char* rawValue = std::getenv(envVar.c_str());
        if (rawValue == nullptr || *rawValue == '\0') continue;
        auto candidate = expandUserPath(rawValue);
        if (!candidate.is_absolute())
        {
            std::error_code error;
            candidate = fs::absolute(candidate, error);
            if (error) continue;
        }
        const auto suffix = environmentPathSuffix(envVar);
        return suffix.empty() ? candidate : candidate / suffix;
    }
#ifdef _WIN32
    if (!cache.windowsPath.empty()) return cache.windowsPath;
#else
    if (!cache.linuxPath.empty()) return cache.linuxPath;
#endif
    return cache.cachePaths.empty() ? fs::path{} : cache.cachePaths.front();
}

std::vector<CacheDefinition> mergeCaches(const std::vector<CacheDefinition>& base,
                                         const std::vector<CacheDefinition>& extra)
{
    std::vector<CacheDefinition> merged = base;
    for (const auto& cache : extra)
    {
        const bool present = std::any_of(merged.begin(), merged.end(), [&](const auto& existing) {
            return StringUtils::equalsIgnoreCase(existing.name, cache.name) ||
                std::any_of(existing.aliases.begin(), existing.aliases.end(), [&](const auto& alias) {
                    return StringUtils::equalsIgnoreCase(alias, cache.name);
                });
        });
        if (!present) merged.push_back(cache);
    }
    return merged;
}

std::chrono::seconds computeAge(const fs::file_time_type& modified)
{
    if (modified == fs::file_time_type{}) return std::chrono::seconds{0};
    const auto delta = fs::file_time_type::clock::now() - modified;
    return delta <= fs::file_time_type::duration::zero()
        ? std::chrono::seconds{0}
        : std::chrono::duration_cast<std::chrono::seconds>(delta);
}

ScanEntryMetadata toMetadata(const Filesystem::EntryMetadata& entry)
{
    return {entry.relativePath, entry.bytes, entry.modifiedTicks, entry.identityA, entry.identityB, entry.directory};
}

bool equalEntry(const ScanEntryMetadata& lhs, const ScanEntryMetadata& rhs)
{
    return lhs.relativePath == rhs.relativePath && lhs.bytes == rhs.bytes &&
           lhs.modifiedTicks == rhs.modifiedTicks && lhs.identityA == rhs.identityA &&
           lhs.identityB == rhs.identityB && lhs.directory == rhs.directory;
}

struct ChangeCounts
{
    uint64_t added = 0;
    uint64_t modified = 0;
    uint64_t deleted = 0;
    uint64_t renamed = 0;
};

ChangeCounts compareEntries(const std::vector<ScanEntryMetadata>& oldEntries,
                            const std::vector<ScanEntryMetadata>& currentEntries)
{
    std::map<std::string, const ScanEntryMetadata*> oldByPath;
    std::map<std::string, const ScanEntryMetadata*> currentByPath;
    for (const auto& entry : oldEntries) oldByPath[entry.relativePath] = &entry;
    for (const auto& entry : currentEntries) currentByPath[entry.relativePath] = &entry;
    ChangeCounts counts;
    std::vector<const ScanEntryMetadata*> removed;
    std::vector<const ScanEntryMetadata*> added;
    for (const auto& [path, entry] : currentByPath)
    {
        const auto old = oldByPath.find(path);
        if (old == oldByPath.end()) added.push_back(entry);
        else if (!equalEntry(*old->second, *entry)) ++counts.modified;
    }
    for (const auto& [path, entry] : oldByPath)
        if (currentByPath.find(path) == currentByPath.end()) removed.push_back(entry);
    for (const auto* entry : added)
    {
        const auto match = std::find_if(removed.begin(), removed.end(), [&](const auto* old) {
            return old->identityA != 0 && old->identityA == entry->identityA && old->identityB == entry->identityB;
        });
        if (match != removed.end()) { ++counts.renamed; removed.erase(match); }
        else ++counts.added;
    }
    counts.deleted = removed.size();
    return counts;
}

struct WorkResult
{
    ScanResult result;
    uint64_t elapsedMilliseconds = 0;
    uint64_t filesVisited = 0;
    uint64_t directoriesVisited = 0;
    uint64_t bytesInspected = 0;
    uint64_t filesystemErrors = 0;
    bool metadataHit = false;
    ChangeCounts changes;
};

WorkResult scanOne(const CacheDefinition& cache,
                   const AppConfig& config,
                   const ScanSnapshot* previousSnapshot,
                   const ScanOptions& options)
{
    WorkResult work;
    const auto start = std::chrono::steady_clock::now();
    const auto path = resolveConfiguredPath(cache);
    auto& result = work.result;
    result.name = cache.name;
    result.aliases = cache.aliases;
    result.location = path;
    result.category = cache.category;
    result.enabled = cache.enabled;
    result.active = ToolDetector::getInstance().isInstalled(cache.name) ||
        std::any_of(cache.aliases.begin(), cache.aliases.end(), [](const auto& alias) {
            return ToolDetector::getInstance().isInstalled(alias);
        });
    result.warnings = ToolDetector::getInstance().getWarningsForCache(cache.name);

    const bool configuredSkip = std::any_of(config.disabledCaches.begin(), config.disabledCaches.end(), [&](const auto& value) {
        return StringUtils::equalsIgnoreCase(value, result.name);
    }) || std::any_of(config.ignoredCaches.begin(), config.ignoredCaches.end(), [&](const auto& value) {
        return StringUtils::equalsIgnoreCase(value, result.name);
    });
    if (configuredSkip)
    {
        result.skipped = true;
        result.error = "ignored by configuration";
    }
    else if (!Filesystem::exists(path))
    {
        result.error = "missing directory";
    }
    else if (!Application::isInterrupted())
    {
        CachedScanMetadata cached;
        const bool conservative = Filesystem::isConservativeFilesystem(path);
        const bool canUseCache = options.mode == ScanMode::incremental && !conservative &&
                                 ScanMetadataStore::load(cache.name, path, cached, nullptr);
        const auto summary = Filesystem::inspectDirectory(path);
        result.found = summary.exists;
        result.bytes = summary.bytes;
        result.files = summary.files;
        result.directories = summary.directories;
        result.modified = Filesystem::lastModified(path);
        result.age = computeAge(result.modified);
        result.fileTypeBytes = summary.fileTypeBytes;
        work.filesVisited = summary.files;
        work.directoriesVisited = summary.directories;
        work.filesystemErrors = summary.filesystemErrors + (summary.success ? 0 : 1);
        work.bytesInspected = summary.bytes;

        std::vector<ScanEntryMetadata> currentEntries;
        currentEntries.reserve(summary.entries.size());
        for (const auto& entry : summary.entries) currentEntries.push_back(toMetadata(entry));
        if (canUseCache && cached.complete)
        {
            work.changes = compareEntries(cached.entries, currentEntries);
            work.metadataHit = work.changes.added == 0 && work.changes.modified == 0 &&
                               work.changes.deleted == 0 && work.changes.renamed == 0;
            if (work.metadataHit)
            {
                result.bytes = cached.bytes;
                result.files = cached.files;
                result.directories = cached.directories;
                result.fileTypeBytes = cached.fileTypeBytes;
                work.bytesInspected = 0;
            }
        }
        if (options.mode == ScanMode::incremental && options.mode != ScanMode::noCache && result.found && summary.success)
        {
            CachedScanMetadata fresh;
            fresh.cacheName = cache.name;
            fresh.rootPath = path.string();
            fresh.complete = true;
            fresh.bytes = result.bytes;
            fresh.files = result.files;
            fresh.directories = result.directories;
            fresh.fileTypeBytes = result.fileTypeBytes;
            fresh.entries = std::move(currentEntries);
            ScanMetadataStore::save(fresh, nullptr);
        }
        if (!summary.success)
        {
            result.found = false;
            result.skipped = true;
            result.error = summary.error.empty() ? "unreadable directory" : summary.error;
        }
    }

    if (previousSnapshot != nullptr)
    {
        const auto previous = std::find_if(previousSnapshot->results.begin(), previousSnapshot->results.end(), [&](const auto& past) {
            return StringUtils::equalsIgnoreCase(past.name, result.name);
        });
        if (previous != previousSnapshot->results.end())
            result.growthBytes = static_cast<int64_t>(result.bytes) - static_cast<int64_t>(previous->bytes);
    }
    work.elapsedMilliseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
    return work;
}
}

std::vector<ScanResult> ScannerEngine::scan(const std::vector<std::string>& filters, const AppConfig& config)
{
    return scan(filters, config, ScanOptions{});
}

std::vector<ScanResult> ScannerEngine::scan(const std::vector<std::string>& filters,
                                            const AppConfig& config,
                                            const ScanOptions& options)
{
    metrics_ = {};
    const auto scanStart = std::chrono::steady_clock::now();
    auto caches = mergeCaches(CacheRegistry::getCaches(), config.customCaches);
    auto matchesFilter = [&](const CacheDefinition& cache) {
        return filters.empty() || std::any_of(filters.begin(), filters.end(), [&](const auto& filter) {
            return StringUtils::equalsIgnoreCase(cache.name, filter) ||
                std::any_of(cache.aliases.begin(), cache.aliases.end(), [&](const auto& alias) {
                    return StringUtils::equalsIgnoreCase(alias, filter);
                });
        });
    };
    caches.erase(std::remove_if(caches.begin(), caches.end(), [&](const auto& cache) { return !matchesFilter(cache); }), caches.end());
    auto plugins = PluginLoader::getInstance().loadPlugins();
    plugins.erase(std::remove_if(plugins.begin(), plugins.end(), [&](const auto& cache) { return !matchesFilter(cache); }), plugins.end());
    caches = mergeCaches(caches, plugins);

    const auto history = ScanHistory::getInstance().getHistory(2);
    const ScanSnapshot* previous = history.size() > 1 ? &history[1] : nullptr;
    const auto hardware = std::max(1U, std::thread::hardware_concurrency());
    const std::size_t workerCount = caches.empty() ? 0 : std::min<std::size_t>(caches.size(),
        options.workerCount == 0 ? std::min<unsigned>(hardware, 8U) : std::min<std::size_t>(options.workerCount, 8));
    metrics_.workerCount = workerCount;
    metrics_.cachesScanned = caches.size();
    std::vector<WorkResult> work(caches.size());
    if (workerCount > 0)
    {
        ThreadPool pool(workerCount);
        std::vector<std::future<WorkResult>> futures;
        futures.reserve(caches.size());
        for (const auto& cache : caches)
            futures.push_back(pool.enqueue([&, cache] { return scanOne(cache, config, previous, options); }));
        for (std::size_t i = 0; i < futures.size(); ++i)
        {
            try { work[i] = futures[i].get(); }
            catch (const std::exception& exception) { work[i].result.name = caches[i].name; work[i].result.skipped = true; work[i].result.error = exception.what(); ++metrics_.filesystemErrors; }
        }
    }

    std::vector<ScanResult> results;
    results.reserve(work.size());
    std::map<std::string, uint64_t> categoryTimes;
    for (const auto& item : work)
    {
        results.push_back(item.result);
        metrics_.filesVisited += item.filesVisited;
        metrics_.directoriesVisited += item.directoriesVisited;
        metrics_.bytesInspected += item.bytesInspected;
        metrics_.filesystemErrors += item.filesystemErrors;
        metrics_.metadataHits += item.metadataHit ? 1 : 0;
        metrics_.metadataMisses += item.metadataHit ? 0 : 1;
        metrics_.addedEntries += item.changes.added;
        metrics_.modifiedEntries += item.changes.modified;
        metrics_.deletedEntries += item.changes.deleted;
        metrics_.renamedEntries += item.changes.renamed;
        categoryTimes[item.result.category] += item.elapsedMilliseconds;
        metrics_.slowestCaches.emplace_back(item.result.name, item.elapsedMilliseconds);
    }
    std::sort(metrics_.slowestCaches.begin(), metrics_.slowestCaches.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.second != rhs.second) return lhs.second > rhs.second;
        return lhs.first < rhs.first;
    });
    if (metrics_.slowestCaches.size() > 5) metrics_.slowestCaches.resize(5);
    metrics_.categoryMilliseconds.assign(categoryTimes.begin(), categoryTimes.end());
    metrics_.durationMilliseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - scanStart).count());

    std::vector<ScanResult> filtered;
    for (const auto& result : results)
        if (result.skipped || filters.empty() || std::any_of(filters.begin(), filters.end(), [&](const auto& filter) { return matchesQuery(result, filter); }))
            filtered.push_back(result);
    return filtered;
}

const ScanMetrics& ScannerEngine::lastMetrics() const
{
    return metrics_;
}
