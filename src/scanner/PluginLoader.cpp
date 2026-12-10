#include "scanner/PluginLoader.hpp"

#include "core/Config.hpp"
#include "platform/Filesystem.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unordered_set>
#include <vector>

using json = nlohmann::json;

namespace {
constexpr const char* kApiVersion = "2";

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool validIdentifier(const std::string& value)
{
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_' || c == '.'; });
}

bool validVersion(const std::string& value)
{
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isdigit(c) || std::isalpha(c) || c == '.' || c == '-' || c == '+'; });
}

bool validPath(const std::filesystem::path& path)
{
    if (path.empty() || !path.is_absolute() || Filesystem::isProtectedPath(path)) return false;
    for (const auto& part : path) if (part == "..") return false;
    return true;
}

std::filesystem::path normalizePath(const std::filesystem::path& path) { return path.empty() ? std::filesystem::path{} : path.lexically_normal(); }

std::vector<std::string> strings(const json& source, const char* key)
{
    std::vector<std::string> values;
    if (!source.contains(key) || !source[key].is_array()) return values;
    for (const auto& value : source[key]) if (value.is_string()) values.push_back(value.get<std::string>());
    return values;
}

std::string digest(const std::string& content)
{
    constexpr std::array<uint32_t, 64> constants = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    auto rotate = [](uint32_t value, unsigned count) { return (value >> count) | (value << (32U - count)); };
    std::vector<uint8_t> data(content.begin(), content.end());
    const uint64_t bitLength = static_cast<uint64_t>(data.size()) * 8;
    data.push_back(0x80);
    while ((data.size() % 64) != 56) data.push_back(0);
    for (int shift = 56; shift >= 0; shift -= 8) data.push_back(static_cast<uint8_t>(bitLength >> shift));
    std::array<uint32_t, 8> state = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    for (std::size_t offset = 0; offset < data.size(); offset += 64) {
        std::array<uint32_t, 64> words{};
        for (std::size_t i = 0; i < 16; ++i) words[i] = (static_cast<uint32_t>(data[offset + i * 4]) << 24) | (static_cast<uint32_t>(data[offset + i * 4 + 1]) << 16) | (static_cast<uint32_t>(data[offset + i * 4 + 2]) << 8) | data[offset + i * 4 + 3];
        for (std::size_t i = 16; i < words.size(); ++i) {
            const uint32_t s0 = rotate(words[i - 15], 7) ^ rotate(words[i - 15], 18) ^ (words[i - 15] >> 3);
            const uint32_t s1 = rotate(words[i - 2], 17) ^ rotate(words[i - 2], 19) ^ (words[i - 2] >> 10);
            words[i] = words[i - 16] + s0 + words[i - 7] + s1;
        }
        auto working = state;
        for (std::size_t i = 0; i < words.size(); ++i) {
            const uint32_t s1 = rotate(working[4], 6) ^ rotate(working[4], 11) ^ rotate(working[4], 25);
            const uint32_t choice = (working[4] & working[5]) ^ (~working[4] & working[6]);
            const uint32_t temp1 = working[7] + s1 + choice + constants[i] + words[i];
            const uint32_t s0 = rotate(working[0], 2) ^ rotate(working[0], 13) ^ rotate(working[0], 22);
            const uint32_t majority = (working[0] & working[1]) ^ (working[0] & working[2]) ^ (working[1] & working[2]);
            const uint32_t temp2 = s0 + majority;
            working = {temp1 + temp2, working[0], working[1], working[2], working[3] + temp1, working[4], working[5], working[6]};
        }
        for (std::size_t i = 0; i < state.size(); ++i) state[i] += working[i];
    }
    std::ostringstream output;
    output << "sha256:" << std::hex << std::setfill('0');
    for (const auto value : state) output << std::setw(8) << value;
    return output.str();
}

std::string currentPlatform()
{
#ifdef _WIN32
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

CacheDefinition parseCache(const json& source)
{
    CacheDefinition cache;
    if (!source.is_object()) return cache;
    if (source.contains("name") && source["name"].is_string()) cache.name = source["name"].get<std::string>();
    if (source.contains("category") && source["category"].is_string()) cache.category = source["category"].get<std::string>();
    if (source.contains("description") && source["description"].is_string()) cache.description = source["description"].get<std::string>();
    if (source.contains("enabled") && source["enabled"].is_boolean()) cache.enabled = source["enabled"].get<bool>();
    if (source.contains("priority") && source["priority"].is_number_integer()) cache.priority = source["priority"].get<int>();
    cache.aliases = strings(source, "aliases");
    cache.environmentVariables = strings(source, "environmentVariables");
    cache.osSupport = strings(source, "osSupport");
    if (source.contains("cachePaths") && source["cachePaths"].is_array()) for (const auto& path : source["cachePaths"]) if (path.is_string()) cache.cachePaths.push_back(normalizePath(path.get<std::string>()));
#ifdef _WIN32
    if (source.contains("windowsPath") && source["windowsPath"].is_string()) cache.windowsPath = normalizePath(source["windowsPath"].get<std::string>());
    else if (source.contains("path") && source["path"].is_string()) cache.windowsPath = normalizePath(source["path"].get<std::string>());
#else
    if (source.contains("linuxPath") && source["linuxPath"].is_string()) cache.linuxPath = normalizePath(source["linuxPath"].get<std::string>());
    else if (source.contains("path") && source["path"].is_string()) cache.linuxPath = normalizePath(source["path"].get<std::string>());
#endif
    return cache;
}

std::filesystem::path pluginDirectory()
{
#ifdef _WIN32
    if (const char* value = std::getenv("APPDATA")) return std::filesystem::path(value) / "devclean" / "plugins";
#else
    if (const char* value = std::getenv("HOME")) return std::filesystem::path(value) / ".config" / "devclean" / "plugins";
#endif
    return {};
}
}

PluginLoader& PluginLoader::getInstance() { static PluginLoader instance; return instance; }

std::vector<CacheDefinition> PluginLoader::loadPlugins()
{
    loadedPlugins.clear(); failedPlugins.clear(); loadedPluginNames.clear();
    const auto directory = pluginDirectory();
    if (!directory.empty()) loadPluginsFromDirectory(directory);
    return loadedPlugins;
}

void PluginLoader::loadPluginsFromDirectory(const std::filesystem::path& directory)
{
    if (!std::filesystem::is_directory(directory)) return;
    const AppConfig config = ConfigLoader::load();
    std::unordered_set<std::string> ids;
    std::unordered_set<std::string> names;
    try {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(directory)) if (entry.is_regular_file() && entry.path().extension() == ".json") files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        for (const auto& file : files) {
            const auto validation = validatePluginFile(file);
            if (!validation.valid) { failedPlugins.push_back(file.filename().string()); continue; }
            const auto& descriptor = validation.descriptor;
            if (ids.contains(lower(descriptor.id))) { failedPlugins.push_back(file.filename().string()); continue; }
            if (std::find_if(config.disabledPlugins.begin(), config.disabledPlugins.end(), [&](const auto& id) { return lower(id) == lower(descriptor.id); }) != config.disabledPlugins.end()) continue;
            const auto version = config.pluginVersionPins.find(descriptor.id);
            if (version != config.pluginVersionPins.end() && version->second != descriptor.version) { failedPlugins.push_back(file.filename().string()); continue; }
            const auto integrity = config.pluginIntegrityPins.find(descriptor.id);
            if (integrity != config.pluginIntegrityPins.end() && integrity->second != descriptor.integrity) { failedPlugins.push_back(file.filename().string()); continue; }
            ids.insert(lower(descriptor.id));
            for (const auto& cache : validation.caches) {
                if (!names.insert(lower(cache.name)).second) { std::cerr << "Warning: Duplicate plugin cache ignored: " << cache.name << '\n'; continue; }
                loadedPlugins.push_back(cache);
            }
            loadedPluginNames.push_back(descriptor.id);
        }
    } catch (const std::exception& error) { std::cerr << "Warning: Error reading plugin directory: " << error.what() << '\n'; }
}

PluginValidationResult PluginLoader::validatePluginFile(const std::filesystem::path& pluginPath) const
{
    PluginValidationResult result;
    result.descriptor.filePath = pluginPath;
    try {
        std::ifstream input(pluginPath, std::ios::binary);
        if (!input) { result.errors.push_back("file cannot be opened"); return result; }
        const std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        const json root = json::parse(content);
        if (!root.is_object()) { result.errors.push_back("root must be an object"); return result; }
        result.descriptor.integrity = digest(content);
        const bool legacy = !root.contains("plugin");
        result.descriptor.legacy = legacy;
        const json metadata = legacy ? root : root.at("plugin");
        if (!metadata.is_object()) { result.errors.push_back("plugin metadata must be an object"); return result; }
        const auto get = [&](const char* key) { return metadata.contains(key) && metadata[key].is_string() ? metadata[key].get<std::string>() : std::string{}; };
        result.descriptor.id = get(legacy ? "name" : "id");
        result.descriptor.displayName = legacy ? result.descriptor.id : get("displayName");
        result.descriptor.version = legacy ? "legacy" : get("version");
        result.descriptor.author = get("author"); result.descriptor.description = get("description");
        result.descriptor.supportedApiVersions = strings(metadata, "supportedApiVersions");
        result.descriptor.supportedPlatforms = strings(metadata, "supportedPlatforms");
        result.descriptor.capabilities = strings(metadata, "requiredCapabilities");
        result.descriptor.safetyClassification = get("safetyClassification");
        if (result.descriptor.safetyClassification.empty()) result.descriptor.safetyClassification = "conservative";
        if (!validIdentifier(result.descriptor.id)) result.errors.push_back("id must contain only letters, digits, '-', '_' or '.'");
        if (!legacy && !validVersion(result.descriptor.version)) result.errors.push_back("version is missing or invalid");
        if (!legacy && std::find(result.descriptor.supportedApiVersions.begin(), result.descriptor.supportedApiVersions.end(), kApiVersion) == result.descriptor.supportedApiVersions.end() && std::find(result.descriptor.supportedApiVersions.begin(), result.descriptor.supportedApiVersions.end(), "2.x") == result.descriptor.supportedApiVersions.end()) result.errors.push_back("plugin does not support DevClean API version 2");
        if (!result.descriptor.supportedPlatforms.empty() && std::find(result.descriptor.supportedPlatforms.begin(), result.descriptor.supportedPlatforms.end(), currentPlatform()) == result.descriptor.supportedPlatforms.end()) result.errors.push_back("plugin is not compatible with this platform");
        static const std::unordered_set<std::string> allowed = {"cache-discovery", "metadata-inspection", "analysis-contribution", "report-extension"};
        for (const auto& capability : result.descriptor.capabilities) if (!allowed.contains(capability)) result.errors.push_back("unsupported capability: " + capability);
        if (!legacy && result.descriptor.safetyClassification != "conservative" && result.descriptor.safetyClassification != "review") result.errors.push_back("safetyClassification must be conservative or review");
        const json caches = legacy ? json::array({root}) : (root.contains("caches") && root["caches"].is_array() ? root["caches"] : json::array());
        if (caches.empty()) result.errors.push_back("plugin must define at least one cache");
        std::unordered_set<std::string> cacheNames;
        for (const auto& item : caches) {
            CacheDefinition cache = parseCache(item);
            if (!validatePluginDefinition(cache, result.errors)) continue;
            if (!cacheNames.insert(lower(cache.name)).second) { result.errors.push_back("duplicate cache name: " + cache.name); continue; }
            result.caches.push_back(std::move(cache));
        }
        result.descriptor.cacheCount = result.caches.size();
        result.valid = result.errors.empty();
    } catch (const std::exception& error) { result.errors.push_back(std::string("invalid JSON or schema: ") + error.what()); }
    return result;
}

bool PluginLoader::validatePluginDefinition(const CacheDefinition& cache, std::vector<std::string>& errors) const
{
    if (!validIdentifier(cache.name)) errors.push_back("cache name is invalid");
    if (cache.category.empty()) errors.push_back("cache category is required");
#ifdef _WIN32
    if (!validPath(cache.windowsPath)) errors.push_back("cache path must be absolute and non-protected");
#else
    if (!validPath(cache.linuxPath)) errors.push_back("cache path must be absolute and non-protected");
#endif
    for (const auto& path : cache.cachePaths) if (!validPath(path)) errors.push_back("alternate cache path is invalid");
    for (const auto& platform : cache.osSupport) if (platform != "linux" && platform != "windows" && platform != "macos") errors.push_back("unsupported platform: " + platform);
    return errors.empty();
}

std::vector<PluginDescriptor> PluginLoader::listPlugins() const
{
    std::vector<PluginDescriptor> result;
    const auto directory = pluginDirectory();
    if (!std::filesystem::is_directory(directory)) return result;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().extension() != ".json") continue;
        auto validation = validatePluginFile(entry.path());
        if (validation.valid) result.push_back(std::move(validation.descriptor));
    }
    return result;
}

bool PluginLoader::setPluginEnabled(const std::string& pluginId, bool enabled, std::string& error) const
{
    AppConfig config = ConfigLoader::load();
    const auto plugins = listPlugins();
    const auto it = std::find_if(plugins.begin(), plugins.end(), [&](const auto& plugin) { return lower(plugin.id) == lower(pluginId); });
    if (it == plugins.end()) { error = "plugin not found or invalid"; return false; }
    config.disabledPlugins.erase(std::remove_if(config.disabledPlugins.begin(), config.disabledPlugins.end(), [&](const auto& id) { return lower(id) == lower(pluginId); }), config.disabledPlugins.end());
    if (!enabled) config.disabledPlugins.push_back(it->id);
    ConfigLoader::save(config);
    return true;
}

std::vector<std::string> PluginLoader::getLoadedPluginNames() const { return loadedPluginNames; }
std::vector<std::string> PluginLoader::getFailedPlugins() const { return failedPlugins; }
