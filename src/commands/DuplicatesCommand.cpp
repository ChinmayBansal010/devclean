#include "commands/DuplicatesCommand.hpp"

#include "core/Config.hpp"
#include "engine/DuplicateDetector.hpp"
#include "scanner/CacheRegistry.hpp"
#include "scanner/PluginLoader.hpp"
#include "utils/Formatter.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {
std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

DuplicateHashStrategy hashStrategy(const std::string& value)
{
    const auto normalized = lower(value);
    if (normalized == "none") return DuplicateHashStrategy::none;
    if (normalized == "quick") return DuplicateHashStrategy::quick;
    if (normalized == "full") return DuplicateHashStrategy::full;
    return DuplicateHashStrategy::automatic;
}

std::vector<CacheDefinition> cachesFor(const ParsedArgs& args, const AppConfig& config)
{
    auto caches = CacheRegistry::getCaches();
    for (const auto& custom : config.customCaches)
        if (std::none_of(caches.begin(), caches.end(), [&](const auto& existing) { return lower(existing.name) == lower(custom.name); }))
            caches.push_back(custom);
    auto plugins = PluginLoader::getInstance().loadPlugins();
    caches.insert(caches.end(), plugins.begin(), plugins.end());
    caches.erase(std::remove_if(caches.begin(), caches.end(), [&](const auto& cache) {
        if (!args.targets.empty() && !std::any_of(args.targets.begin(), args.targets.end(), [&](const auto& target) {
            if (lower(cache.name) == lower(target)) return true;
            return std::any_of(cache.aliases.begin(), cache.aliases.end(), [&](const auto& alias) { return lower(alias) == lower(target); });
        })) return true;
        return !args.category.empty() && lower(cache.category) != lower(args.category);
    }), caches.end());
    return caches;
}

std::filesystem::path cachePath(const CacheDefinition& cache)
{
    for (const auto& variable : cache.environmentVariables)
    {
        const char* value = std::getenv(variable.c_str());
        if (value != nullptr && *value != '\0')
        {
            const std::filesystem::path base(value);
            if (variable == "CARGO_HOME") return base / "registry";
            if (variable == "RUSTUP_HOME") return base / "toolchains";
            if (variable == "GRADLE_USER_HOME") return base / "caches";
            if (variable == "CONAN_USER_HOME") return base / "p";
            if (variable == "VCPKG_ROOT") return base / "downloads";
            if (variable == "XDG_CACHE_HOME") return base / "pacman";
            return base;
        }
    }
#ifdef _WIN32
    if (!cache.windowsPath.empty()) return cache.windowsPath;
#else
    if (!cache.linuxPath.empty()) return cache.linuxPath;
#endif
    return cache.cachePaths.empty() ? std::filesystem::path{} : cache.cachePaths.front();
}
}

int DuplicatesCommand::execute(const ParsedArgs& args)
{
    const auto config = ConfigLoader::load();
    const auto caches = cachesFor(args, config);
    std::vector<std::filesystem::path> roots;
    for (const auto& cache : caches)
    {
        const auto path = cachePath(cache);
        if (!path.empty())
        {
            roots.push_back(path);
        }
    }
    DuplicateScanOptions options;
    options.hashStrategy = hashStrategy(args.hashStrategy);
    const auto report = findDuplicateCandidates(roots, options);

    if (lower(args.reportFormat) == "html")
    {
        std::cout << "<html><body><h1>devclean duplicate candidates</h1><ul>";
        for (const auto& group : report.groups)
            std::cout << "<li>" << group.size << " bytes, " << group.files.size() << " files, " << group.reclaimableBytes << " reclaimable</li>";
        std::cout << "</ul></body></html>\n";
        return 0;
    }
    if (lower(args.reportFormat) == "markdown")
    {
        std::cout << "# devclean duplicate candidates\n\n";
        for (const auto& group : report.groups)
        {
            std::cout << "- " << group.size << " bytes, " << group.files.size() << " files, " << group.reclaimableBytes << " reclaimable\n";
            for (const auto& path : group.files) std::cout << "  - " << path.string() << '\n';
        }
        return 0;
    }
    if (lower(args.reportFormat) == "json" || args.json)
    {
        nlohmann::json payload{{"command", "duplicates"}, {"modifies_filesystem", false},
                               {"files_considered", report.filesConsidered}, {"bytes_considered", report.bytesConsidered},
                               {"bytes_inspected", report.bytesInspected}, {"filesystem_errors", report.filesystemErrors},
                               {"hard_linked_files_excluded", report.hardLinkedFilesExcluded},
                               {"duration_ms", report.durationMilliseconds}, {"hash_strategy", args.hashStrategy},
                               {"groups", nlohmann::json::array()}};
        for (const auto& group : report.groups)
        {
            nlohmann::json item{{"size_bytes", group.size}, {"reclaimable_bytes", group.reclaimableBytes},
                                {"hash", group.hash}, {"hash_verified", group.hashVerified}, {"files", nlohmann::json::array()}};
            for (const auto& path : group.files) item["files"].push_back(path.string());
            payload["groups"].push_back(std::move(item));
        }
        std::cout << payload.dump(2) << '\n';
        return 0;
    }
    if (!args.reportFormat.empty() && lower(args.reportFormat) == "csv")
    {
        std::cout << "size_bytes,reclaimable_bytes,hash_verified,path\n";
        for (const auto& group : report.groups)
            for (const auto& path : group.files)
                std::cout << group.size << ',' << group.reclaimableBytes << ',' << (group.hashVerified ? "true" : "false") << ',' << path.string() << '\n';
        return 0;
    }
    std::cout << "Duplicate candidates\n--------------------\n";
    std::cout << "Files considered: " << report.filesConsidered << "\nGroups: " << report.groups.size()
              << "\nPotential reclaimable space: ";
    uint64_t reclaimable = 0;
    for (const auto& group : report.groups) reclaimable += group.reclaimableBytes;
    std::cout << Formatter::formatBytes(reclaimable) << "\n";
    for (const auto& group : report.groups)
    {
        std::cout << "\n- " << Formatter::formatBytes(group.size) << " x " << group.files.size()
                  << " (" << Formatter::formatBytes(group.reclaimableBytes) << " reclaimable)\n";
        for (const auto& path : group.files) std::cout << "  " << path.string() << '\n';
    }
    if (report.filesystemErrors > 0) std::cout << "\nFilesystem errors: " << report.filesystemErrors << '\n';
    return 0;
}
