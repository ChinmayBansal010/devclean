#pragma once

#include "scanner/CacheDefinition.hpp"

#include <string>
#include <cstdint>
#include <map>
#include <vector>

struct PolicySettings
{
    std::vector<std::string> includes;
    std::vector<std::string> excludes;
    uint64_t retentionSeconds = 0;
    uint64_t minimumAgeSeconds = 0;
    uint64_t maxCleanupBytes = 0;
    std::string safetyLevel = "normal";
};

struct ToolPolicy
{
    PolicySettings settings;
};

struct PolicyConfig
{
    PolicySettings global;
    std::map<std::string, uint64_t> categoryRetentionSeconds;
    std::map<std::string, ToolPolicy> tools;
};

struct AppConfig
{
    int schemaVersion = 4;
    std::vector<std::string> disabledCaches;
    std::vector<std::string> ignoredCaches;
    std::string defaultColor = "none";
    std::string defaultSort = "name";
    std::string defaultCategory;
    std::string version = "1.0.1";
    std::vector<CacheDefinition> customCaches;
    std::vector<std::string> disabledPlugins;
    std::map<std::string, std::string> pluginVersionPins;
    std::map<std::string, std::string> pluginIntegrityPins;
    std::string activeProfile;
    std::map<std::string, PolicySettings> profileOverrides;
    PolicyConfig policy;
};

class ConfigLoader
{
public:
    static AppConfig load();
    static void save(const AppConfig& config);
};
