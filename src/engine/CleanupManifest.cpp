#include "engine/CleanupManifest.hpp"

#include "platform/Filesystem.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <random>
#include <sstream>
#include <stdexcept>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {
std::string nowString()
{
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::ostringstream output;
    output << std::put_time(std::gmtime(&now), "%Y-%m-%dT%H:%M:%SZ");
    return output.str();
}

CleanupOperationStatus statusFromString(const std::string& value)
{
    if (value == "in_progress") return CleanupOperationStatus::inProgress;
    if (value == "completed") return CleanupOperationStatus::completed;
    if (value == "partially_completed") return CleanupOperationStatus::partiallyCompleted;
    if (value == "failed") return CleanupOperationStatus::failed;
    if (value == "recovered") return CleanupOperationStatus::recovered;
    return CleanupOperationStatus::planned;
}

json entryToJson(const CleanupManifestEntry& entry)
{
    return {{"cache", entry.cache}, {"original_path", entry.originalPath},
            {"quarantine_path", entry.quarantinePath}, {"bytes", entry.bytes},
            {"files", entry.files}, {"modified", entry.modified}, {"reason", entry.reason},
            {"safety_policy", entry.safetyPolicy}, {"warnings", entry.warnings},
            {"execution_eligible", entry.executionEligible},
            {"confirmation_required", entry.confirmationRequired}, {"completed", entry.completed},
            {"recoverable", entry.recoverable}, {"status", entry.status}, {"error", entry.error}};
}

CleanupManifestEntry entryFromJson(const json& value)
{
    CleanupManifestEntry entry;
    entry.cache = value.value("cache", "");
    entry.originalPath = value.value("original_path", value.value("path", ""));
    entry.quarantinePath = value.value("quarantine_path", "");
    entry.bytes = value.value("bytes", 0ULL);
    entry.files = value.value("files", 0ULL);
    entry.modified = value.value("modified", "");
    entry.reason = value.value("reason", "");
    entry.safetyPolicy = value.value("safety_policy", "");
    if (value.contains("warnings") && value["warnings"].is_array())
        entry.warnings = value["warnings"].get<std::vector<std::string>>();
    entry.executionEligible = value.value("execution_eligible", false);
    entry.confirmationRequired = value.value("confirmation_required", true);
    entry.completed = value.value("completed", false);
    entry.recoverable = value.value("recoverable", false);
    entry.status = value.value("status", "planned");
    entry.error = value.value("error", "");
    return entry;
}

CleanupManifest manifestFromJson(const json& value)
{
    CleanupManifest manifest;
    manifest.operationId = value.value("operation_id", "");
    manifest.createdAt = value.value("created_at", "");
    manifest.status = statusFromString(value.value("status", "planned"));
    manifest.recoverable = value.value("recoverable", false);
    manifest.error = value.value("error", "");
    if (value.contains("entries") && value["entries"].is_array())
        for (const auto& entry : value["entries"])
            if (entry.is_object()) manifest.entries.push_back(entryFromJson(entry));
    return manifest;
}

bool safeManifestPath(const fs::path& path)
{
    if (path.empty()) return false;
    const auto child = fs::weakly_canonical(path);
    const auto parent = fs::weakly_canonical(cleanupDataDirectory());
    auto childIt = child.begin();
    auto parentIt = parent.begin();
    for (; parentIt != parent.end(); ++parentIt, ++childIt)
        if (childIt == child.end() || *childIt != *parentIt) return false;
    return true;
}
}

std::string cleanupOperationStatusName(CleanupOperationStatus status)
{
    switch (status)
    {
    case CleanupOperationStatus::inProgress: return "in_progress";
    case CleanupOperationStatus::completed: return "completed";
    case CleanupOperationStatus::partiallyCompleted: return "partially_completed";
    case CleanupOperationStatus::failed: return "failed";
    case CleanupOperationStatus::recovered: return "recovered";
    case CleanupOperationStatus::planned: return "planned";
    }
    return "failed";
}

std::string createCleanupOperationId()
{
    const auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::mt19937_64 generator(static_cast<uint64_t>(now));
    std::ostringstream stream;
    stream << std::hex << static_cast<uint64_t>(now) << '-' << generator();
    return stream.str();
}

std::string cleanupTimestamp()
{
    return nowString();
}

fs::path cleanupDataDirectory()
{
#ifdef _WIN32
    if (const char* appData = std::getenv("APPDATA")) return fs::path(appData) / "devclean";
#else
    if (const char* home = std::getenv("HOME")) return fs::path(home) / ".config" / "devclean";
#endif
    return {};
}

fs::path cleanupManifestPath(const std::string& operationId)
{
    return operationId.empty() ? fs::path{} : cleanupDataDirectory() / "cleanup" / (operationId + ".json");
}

std::string serializeCleanupManifest(const CleanupManifest& manifest)
{
    json value{{"operation_id", manifest.operationId},
               {"created_at", manifest.createdAt.empty() ? nowString() : manifest.createdAt},
               {"status", cleanupOperationStatusName(manifest.status)},
               {"recoverable", manifest.recoverable}, {"error", manifest.error},
               {"entries", json::array()}};
    for (const auto& entry : manifest.entries) value["entries"].push_back(entryToJson(entry));
    return value.dump(2) + "\n";
}

bool saveCleanupManifest(const CleanupManifest& manifest, std::string* error)
{
    const auto path = cleanupManifestPath(manifest.operationId);
    if (path.empty()) { if (error) *error = "cleanup manifest directory is unavailable"; return false; }
    try
    {
        fs::create_directories(path.parent_path());
        const auto temporary = path.string() + ".tmp-" + createCleanupOperationId();
        { std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
          if (!output) throw std::runtime_error("unable to open temporary manifest");
          output << serializeCleanupManifest(manifest); output.flush();
          if (!output) throw std::runtime_error("unable to write manifest"); }
        std::error_code ec;
        fs::rename(temporary, path, ec);
        if (ec) { fs::remove(path, ec); ec.clear(); fs::rename(temporary, path, ec); }
        if (ec) throw std::runtime_error("unable to atomically replace manifest: " + ec.message());
        return true;
    }
    catch (const std::exception& exception) { if (error) *error = exception.what(); return false; }
}

bool loadCleanupManifest(const std::string& operationId, CleanupManifest& manifest, std::string* error)
{
    try
    {
        std::ifstream input(cleanupManifestPath(operationId), std::ios::binary);
        if (!input) throw std::runtime_error("cleanup operation was not found: " + operationId);
        json value; input >> value;
        if (!value.is_object()) throw std::runtime_error("cleanup manifest is not an object");
        manifest = manifestFromJson(value);
        if (manifest.operationId != operationId) throw std::runtime_error("manifest operation id mismatch");
        return true;
    }
    catch (const std::exception& exception) { if (error) *error = exception.what(); return false; }
}

std::vector<CleanupManifest> listCleanupManifests(std::string* error)
{
    std::vector<CleanupManifest> manifests;
    const auto directory = cleanupDataDirectory() / "cleanup";
    std::error_code ec;
    if (!fs::exists(directory, ec)) return manifests;
    for (fs::directory_iterator it(directory, ec), end; it != end; it.increment(ec))
    {
        if (ec) break;
        if (!it->is_regular_file(ec) || it->path().extension() != ".json") continue;
        CleanupManifest manifest;
        if (loadCleanupManifest(it->path().stem().string(), manifest, error)) manifests.push_back(std::move(manifest));
    }
    std::sort(manifests.begin(), manifests.end(), [](const auto& lhs, const auto& rhs) { return lhs.createdAt > rhs.createdAt; });
    return manifests;
}

bool restoreCleanupManifest(CleanupManifest& manifest, bool force, std::string* error)
{
    bool restored = false;
    bool failure = false;
    for (auto& entry : manifest.entries)
    {
        if (!entry.recoverable || entry.quarantinePath.empty()) continue;
        const fs::path original(entry.originalPath), quarantined(entry.quarantinePath);
        if (!safeManifestPath(quarantined) || !original.is_absolute() || Filesystem::isProtectedPath(original))
        {
            entry.error = "manifest contains an unsafe restore path";
            failure = true;
            continue;
        }
        std::error_code ec;
        if (!fs::exists(quarantined, ec)) { entry.error = "quarantined data is missing"; entry.recoverable = false; failure = true; continue; }
        if (fs::exists(original, ec))
        {
            if (!force) { entry.error = "restore conflict: original path already exists; use --force"; failure = true; continue; }
            const auto conflict = cleanupDataDirectory() / "conflicts" / manifest.operationId / original.filename();
            fs::create_directories(conflict.parent_path(), ec); fs::rename(original, conflict, ec);
            if (ec) { entry.error = "unable to preserve restore conflict: " + ec.message(); failure = true; continue; }
        }
        fs::create_directories(original.parent_path(), ec);
        if (ec) { entry.error = "unable to create restore parent: " + ec.message(); failure = true; continue; }
        fs::rename(quarantined, original, ec);
        if (ec) { entry.error = "restore failed: " + ec.message(); failure = true; continue; }
        entry.completed = false; entry.recoverable = false; entry.status = "recovered"; entry.error.clear(); restored = true;
    }
    const bool remaining = std::any_of(manifest.entries.begin(), manifest.entries.end(), [](const auto& entry) { return entry.recoverable; });
    manifest.recoverable = remaining;
    manifest.status = remaining || failure
        ? (restored ? CleanupOperationStatus::partiallyCompleted : CleanupOperationStatus::failed)
        : CleanupOperationStatus::recovered;
    if (!saveCleanupManifest(manifest, error)) return false;
    return restored && !remaining && !failure;
}
