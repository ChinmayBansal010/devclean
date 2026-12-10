#include "core/Config.hpp"
#include "core/DeveloperProfiles.hpp"
#include "platform/Filesystem.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using json = nlohmann::json;

namespace {

std::vector<std::string> readStringArray(const json& source, const std::string& key)
{
    std::vector<std::string> values;
    if (!source.contains(key) || !source[key].is_array())
        return values;

    for (const auto& item : source[key])
    {
        if (item.is_string())
            values.push_back(item.get<std::string>());
    }
    return values;
}

std::vector<std::filesystem::path> readPathArray(const json& source, const std::string& key)
{
    std::vector<std::filesystem::path> values;
    if (!source.contains(key) || !source[key].is_array())
        return values;

    for (const auto& item : source[key])
    {
        if (item.is_string())
            values.emplace_back(item.get<std::string>());
    }
    return values;
}

uint64_t readUnsigned(const json& source, const char* key)
{
    if (!source.contains(key)) return 0;
    const auto& value = source[key];
    if (value.is_number_unsigned()) return value.get<uint64_t>();
    if (value.is_number_integer() && value.get<int64_t>() >= 0) return static_cast<uint64_t>(value.get<int64_t>());
    return 0;
}

PolicySettings readPolicySettings(const json& source)
{
    PolicySettings settings;
    if (!source.is_object()) return settings;
    settings.includes = readStringArray(source, "includes");
    settings.excludes = readStringArray(source, "excludes");
    settings.retentionSeconds = readUnsigned(source, "retentionSeconds");
    settings.minimumAgeSeconds = readUnsigned(source, "minimumAgeSeconds");
    settings.maxCleanupBytes = readUnsigned(source, "maxCleanupBytes");
    if (source.contains("safetyLevel") && source["safetyLevel"].is_string())
        settings.safetyLevel = source["safetyLevel"].get<std::string>();
    return settings;
}

void writePolicySettings(json& target, const PolicySettings& settings)
{
    target["includes"] = settings.includes;
    target["excludes"] = settings.excludes;
    target["retentionSeconds"] = settings.retentionSeconds;
    target["minimumAgeSeconds"] = settings.minimumAgeSeconds;
    target["maxCleanupBytes"] = settings.maxCleanupBytes;
    target["safetyLevel"] = settings.safetyLevel;
}

void deduplicate(std::vector<std::string>& values)
{
    std::vector<std::string> unique;
    for (const auto& value : values)
        if (!value.empty() && std::find(unique.begin(), unique.end(), value) == unique.end()) unique.push_back(value);
    values = std::move(unique);
}

void normalizePolicy(PolicySettings& settings)
{
    deduplicate(settings.includes);
    deduplicate(settings.excludes);
    std::transform(settings.safetyLevel.begin(), settings.safetyLevel.end(), settings.safetyLevel.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (settings.safetyLevel != "safe" && settings.safetyLevel != "review" &&
        settings.safetyLevel != "aggressive" && settings.safetyLevel != "normal")
        settings.safetyLevel = "normal";
}

std::filesystem::path normalizePath(const std::filesystem::path& path)
{
    if (path.empty())
        return {};
    return path.lexically_normal();
}

bool isValidCacheName(const std::string& value)
{
    if (value.empty())
        return false;

    return std::all_of(value.begin(), value.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_' || c == '.';
    });
}

bool isSafeCustomCache(const CacheDefinition& cache)
{
    if (!isValidCacheName(cache.name))
        return false;

    const auto validatePath = [](const std::filesystem::path& path) {
        if (path.empty())
            return true;
        if (!path.is_absolute())
            return false;
        if (Filesystem::isProtectedPath(path))
            return false;
        for (const auto& part : path)
        {
            if (part == "..")
                return false;
        }
        return true;
    };

    if (!validatePath(cache.linuxPath) || !validatePath(cache.windowsPath))
        return false;

    return std::all_of(cache.cachePaths.begin(), cache.cachePaths.end(), validatePath);
}

void migrateLegacyConfig(json& root)
{
    if (!root.contains("disabledCaches") && root.contains("disabled") && root["disabled"].is_array())
        root["disabledCaches"] = root["disabled"];

    if (!root.contains("ignoredCaches") && root.contains("ignored") && root["ignored"].is_array())
        root["ignoredCaches"] = root["ignored"];

    if (!root.contains("defaultSort") && root.contains("default_sort"))
        root["defaultSort"] = root["default_sort"];

    if (!root.contains("defaultCategory") && root.contains("default_category"))
        root["defaultCategory"] = root["default_category"];

    if (!root.contains("schemaVersion"))
        root["schemaVersion"] = 4;

    if (!root.contains("version"))
        root["version"] = "1.0.0";
}

bool validateConfig(AppConfig& config)
{
    auto deduplicate = [](std::vector<std::string>& values) {
        std::vector<std::string> unique;
        for (const auto& value : values)
        {
            if (std::find(unique.begin(), unique.end(), value) == unique.end())
                unique.push_back(value);
        }
        values = std::move(unique);
    };

    deduplicate(config.disabledCaches);
    deduplicate(config.ignoredCaches);

    if (config.defaultSort.empty())
        config.defaultSort = "name";

    if (config.version.empty())
        config.version = "1.0.0";

    if (config.schemaVersion <= 0)
        config.schemaVersion = 4;

    if (!config.activeProfile.empty() && findDeveloperProfile(config.activeProfile) == nullptr)
        config.activeProfile.clear();
    normalizePolicy(config.policy.global);
    for (auto& [name, settings] : config.profileOverrides) normalizePolicy(settings);
    for (auto& [name, policy] : config.policy.tools) normalizePolicy(policy.settings);
    for (auto it = config.policy.categoryRetentionSeconds.begin(); it != config.policy.categoryRetentionSeconds.end();) {
        if (it->first.empty()) it = config.policy.categoryRetentionSeconds.erase(it);
        else ++it;
    }

    config.customCaches.erase(std::remove_if(config.customCaches.begin(), config.customCaches.end(), [](const CacheDefinition& cache) {
        return !isSafeCustomCache(cache);
    }), config.customCaches.end());

    return true;
}

std::filesystem::path getConfigPath()
{
    std::filesystem::path configPath;

#ifdef _WIN32
    if (const char* appData = std::getenv("APPDATA"))
        configPath = std::filesystem::path(appData) / "devclean" / "config.json";
#else
    if (const char* home = std::getenv("HOME"))
        configPath = std::filesystem::path(home) / ".config" / "devclean" / "config.json";
#endif

    return configPath;
}

} // namespace

AppConfig ConfigLoader::load()
{
    AppConfig config;

    std::filesystem::path configPath = getConfigPath();

    if (configPath.empty() || !std::filesystem::exists(configPath))
        return config;

    bool migrated = false;

    try {
        std::ifstream input(configPath);
        if (!input)
            return config;

        json j;
        input >> j;

        const std::string originalVersion = j.value("version", "");
        const int originalSchemaVersion = j.value("schemaVersion", 0);
        migrateLegacyConfig(j);
        migrated = originalVersion != j.value("version", "") || originalSchemaVersion < 4;

        if (j.contains("disabledCaches") && j["disabledCaches"].is_array()) {
            for (const auto& cache : j["disabledCaches"]) {
                if (cache.is_string())
                    config.disabledCaches.push_back(cache.get<std::string>());
            }
        }

        if (j.contains("ignoredCaches") && j["ignoredCaches"].is_array()) {
            for (const auto& cache : j["ignoredCaches"]) {
                if (cache.is_string())
                    config.ignoredCaches.push_back(cache.get<std::string>());
            }
        }

        config.defaultColor = j.value("defaultColor", "none");
        config.defaultSort = j.value("defaultSort", j.value("default_sort", "name"));
        config.defaultCategory = j.value("defaultCategory", j.value("default_category", ""));
        config.version = j.value("version", "1.0.0");
        config.disabledPlugins = readStringArray(j, "disabledPlugins");
        if (j.contains("pluginVersionPins") && j["pluginVersionPins"].is_object())
            for (const auto& [id, value] : j["pluginVersionPins"].items()) if (value.is_string()) config.pluginVersionPins[id] = value.get<std::string>();
        if (j.contains("pluginIntegrityPins") && j["pluginIntegrityPins"].is_object())
            for (const auto& [id, value] : j["pluginIntegrityPins"].items()) if (value.is_string()) config.pluginIntegrityPins[id] = value.get<std::string>();
        if (j.contains("activeProfile") && j["activeProfile"].is_string())
            config.activeProfile = j["activeProfile"].get<std::string>();

        if (j.contains("profileOverrides") && j["profileOverrides"].is_object())
            for (const auto& [name, value] : j["profileOverrides"].items())
                config.profileOverrides[name] = readPolicySettings(value);

        if (j.contains("policy") && j["policy"].is_object()) {
            const auto& policy = j["policy"];
            if (policy.contains("global")) config.policy.global = readPolicySettings(policy["global"]);
            const auto& retention = policy.contains("categoryRetentionSeconds") ? policy["categoryRetentionSeconds"] : json::object();
            if (retention.is_object())
                for (const auto& [name, value] : retention.items())
                    if (value.is_number_unsigned() || (value.is_number_integer() && value.get<int64_t>() >= 0))
                        config.policy.categoryRetentionSeconds[name] = value.get<uint64_t>();
            if (policy.contains("tools") && policy["tools"].is_object())
                for (const auto& [name, value] : policy["tools"].items()) {
                    const auto& settings = value.contains("settings") ? value["settings"] : value;
                    config.policy.tools[name].settings = readPolicySettings(settings);
                }
        }

        if (j.contains("customCaches") && j["customCaches"].is_array()) {
            for (const auto& customJson : j["customCaches"]) {
                if (!customJson.is_object())
                    continue;

                CacheDefinition cache;
                cache.name = customJson.value("name", "");
                if (cache.name.empty())
                    continue;

                cache.category = customJson.value("category", "");
                cache.description = customJson.value("description", "");
                cache.enabled = customJson.value("enabled", true);
                cache.priority = customJson.value("priority", 0);

                for (const auto& alias : readStringArray(customJson, "aliases"))
                    cache.aliases.push_back(alias);
                for (const auto& variable : readStringArray(customJson, "environmentVariables"))
                    cache.environmentVariables.push_back(variable);
                for (const auto& support : readStringArray(customJson, "osSupport"))
                    cache.osSupport.push_back(support);
                for (const auto& path : readPathArray(customJson, "cachePaths"))
                    cache.cachePaths.push_back(normalizePath(path));

#ifdef _WIN32
                if (customJson.contains("windowsPath") && customJson["windowsPath"].is_string()) {
                    cache.windowsPath = normalizePath(std::filesystem::path(customJson["windowsPath"].get<std::string>()));
                } else if (customJson.contains("path") && customJson["path"].is_string()) {
                    cache.windowsPath = normalizePath(std::filesystem::path(customJson["path"].get<std::string>()));
                }
#else
                if (customJson.contains("linuxPath") && customJson["linuxPath"].is_string()) {
                    cache.linuxPath = normalizePath(std::filesystem::path(customJson["linuxPath"].get<std::string>()));
                } else if (customJson.contains("path") && customJson["path"].is_string()) {
                    cache.linuxPath = normalizePath(std::filesystem::path(customJson["path"].get<std::string>()));
                }
#endif

                if (isSafeCustomCache(cache))
                    config.customCaches.push_back(cache);
            }
        }

        config.schemaVersion = std::max(4, j.value("schemaVersion", 4));

        validateConfig(config);
    } catch (const std::exception& e) {
        std::cerr << "Warning: Failed to load config: " << e.what() << "\n";
    }

    if (migrated)
        save(config);

    return config;
}

void ConfigLoader::save(const AppConfig& config)
{
    std::filesystem::path configPath = getConfigPath();

    if (configPath.empty())
        return;

    try
    {
        std::filesystem::create_directories(configPath.parent_path());

        json j;
        j["schemaVersion"] = std::max(4, config.schemaVersion);
        j["disabledCaches"] = config.disabledCaches;
        j["ignoredCaches"] = config.ignoredCaches;
        j["defaultColor"] = config.defaultColor;
        j["defaultSort"] = config.defaultSort;
        j["defaultCategory"] = config.defaultCategory;
        j["version"] = config.version;
        j["disabledPlugins"] = config.disabledPlugins;
        j["pluginVersionPins"] = config.pluginVersionPins;
        j["pluginIntegrityPins"] = config.pluginIntegrityPins;
        j["activeProfile"] = config.activeProfile;
        json overrides = json::object();
        for (const auto& [name, settings] : config.profileOverrides) writePolicySettings(overrides[name], settings);
        j["profileOverrides"] = overrides;
        writePolicySettings(j["policy"]["global"], config.policy.global);
        j["policy"]["categoryRetentionSeconds"] = config.policy.categoryRetentionSeconds;
        json tools = json::object();
        for (const auto& [name, policy] : config.policy.tools) writePolicySettings(tools[name]["settings"], policy.settings);
        j["policy"]["tools"] = tools;

        json customCaches = json::array();
        for (const auto& cache : config.customCaches) {
            json cacheJson;
            cacheJson["name"] = cache.name;
            cacheJson["category"] = cache.category;
            cacheJson["description"] = cache.description;
            cacheJson["enabled"] = cache.enabled;
            cacheJson["priority"] = cache.priority;
            cacheJson["aliases"] = cache.aliases;
            cacheJson["environmentVariables"] = cache.environmentVariables;
            cacheJson["osSupport"] = cache.osSupport;
            cacheJson["cachePaths"] = json::array();
            for (const auto& path : cache.cachePaths)
                cacheJson["cachePaths"].push_back(path.string());

#ifdef _WIN32
            if (!cache.windowsPath.empty())
                cacheJson["windowsPath"] = cache.windowsPath.string();
#else
            if (!cache.linuxPath.empty())
                cacheJson["linuxPath"] = cache.linuxPath.string();
#endif

            customCaches.push_back(cacheJson);
        }
        j["customCaches"] = customCaches;

        std::ofstream output(configPath, std::ios::trunc);
        if (!output)
        {
            std::cerr << "Warning: Failed to open config for writing: " << configPath << "\n";
            return;
        }

        output << j.dump(2) << '\n';
        if (!output)
            std::cerr << "Warning: Failed to write config: " << configPath << "\n";
    }
    catch (const std::exception& e)
    {
        std::cerr << "Warning: Failed to save config: " << e.what() << "\n";
    }
}
