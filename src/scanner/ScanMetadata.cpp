#include "scanner/ScanMetadata.hpp"

#include <cstdlib>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {
std::string keyFor(const std::string& name)
{
    std::string key = name;
    for (auto& character : key)
        if (!(std::isalnum(static_cast<unsigned char>(character)) || character == '-' || character == '_')) character = '_';
    return key.empty() ? "cache" : key;
}

json toJson(const ScanEntryMetadata& entry)
{
    return {{"path", entry.relativePath}, {"bytes", entry.bytes}, {"modified", entry.modifiedTicks},
            {"identity_a", entry.identityA}, {"identity_b", entry.identityB}, {"directory", entry.directory}};
}

ScanEntryMetadata fromJson(const json& value)
{
    ScanEntryMetadata entry;
    entry.relativePath = value.value("path", "");
    entry.bytes = value.value("bytes", 0ULL);
    entry.modifiedTicks = value.value("modified", 0ULL);
    entry.identityA = value.value("identity_a", 0ULL);
    entry.identityB = value.value("identity_b", 0ULL);
    entry.directory = value.value("directory", false);
    return entry;
}
}

fs::path ScanMetadataStore::directory()
{
#ifdef _WIN32
    if (const char* appData = std::getenv("APPDATA")) return fs::path(appData) / "devclean" / "scan-cache";
#else
    if (const char* home = std::getenv("HOME")) return fs::path(home) / ".config" / "devclean" / "scan-cache";
#endif
    return {};
}

bool ScanMetadataStore::load(const std::string& cacheName,
                             const fs::path& root,
                             CachedScanMetadata& metadata,
                             std::string* error)
{
    try
    {
        std::ifstream input(directory() / (keyFor(cacheName) + ".json"));
        if (!input) return false;
        json value; input >> value;
        if (value.value("cache", "") != cacheName || value.value("root", "") != root.string()) return false;
        metadata.cacheName = cacheName;
        metadata.rootPath = root.string();
        metadata.complete = value.value("complete", false);
        metadata.bytes = value.value("bytes", 0ULL);
        metadata.files = value.value("files", 0ULL);
        metadata.directories = value.value("directories", 0ULL);
        if (value.contains("file_types") && value["file_types"].is_object())
            metadata.fileTypeBytes = value["file_types"].get<std::map<std::string, uint64_t>>();
        if (value.contains("entries") && value["entries"].is_array())
            for (const auto& item : value["entries"])
                metadata.entries.push_back(fromJson(item));
        return true;
    }
    catch (const std::exception& exception) { if (error) *error = exception.what(); return false; }
}

bool ScanMetadataStore::save(const CachedScanMetadata& metadata, std::string* error)
{
    try
    {
        fs::create_directories(directory());
        json value{{"cache", metadata.cacheName}, {"root", metadata.rootPath}, {"complete", metadata.complete},
                   {"bytes", metadata.bytes}, {"files", metadata.files}, {"directories", metadata.directories},
                   {"file_types", metadata.fileTypeBytes}, {"entries", json::array()}};
        for (const auto& entry : metadata.entries) value["entries"].push_back(toJson(entry));
        const auto target = directory() / (keyFor(metadata.cacheName) + ".json");
        const auto temporary = target.string() + ".tmp";
        { std::ofstream output(temporary, std::ios::trunc); if (!output) throw std::runtime_error("unable to open metadata cache"); output << value.dump(2) << '\n'; }
        std::error_code ec; fs::rename(temporary, target, ec);
        if (ec) { fs::remove(target, ec); ec.clear(); fs::rename(temporary, target, ec); }
        if (ec) throw std::runtime_error("unable to replace metadata cache: " + ec.message());
        return true;
    }
    catch (const std::exception& exception) { if (error) *error = exception.what(); return false; }
}

void ScanMetadataStore::clear()
{
    std::error_code ec;
    fs::remove_all(directory(), ec);
}
