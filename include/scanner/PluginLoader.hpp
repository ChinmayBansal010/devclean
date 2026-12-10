#pragma once

#include "scanner/CacheDefinition.hpp"

#include <filesystem>
#include <string>
#include <vector>

struct PluginDescriptor
{
    std::string id;
    std::string displayName;
    std::string version;
    std::string author;
    std::string description;
    std::vector<std::string> supportedApiVersions;
    std::vector<std::string> supportedPlatforms;
    std::vector<std::string> capabilities;
    std::string safetyClassification = "conservative";
    std::filesystem::path filePath;
    std::string integrity;
    bool legacy = false;
    bool enabled = true;
    std::size_t cacheCount = 0;
};

struct PluginValidationResult
{
    bool valid = false;
    PluginDescriptor descriptor;
    std::vector<CacheDefinition> caches;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

class PluginLoader
{
public:
    static PluginLoader& getInstance();

    std::vector<CacheDefinition> loadPlugins();
    void loadPluginsFromDirectory(const std::filesystem::path& pluginDir);
    std::vector<std::string> getLoadedPluginNames() const;
    std::vector<std::string> getFailedPlugins() const;
    std::vector<PluginDescriptor> listPlugins() const;
    PluginValidationResult validatePluginFile(const std::filesystem::path& pluginPath) const;
    bool setPluginEnabled(const std::string& pluginId, bool enabled, std::string& error) const;

private:
    PluginLoader() = default;
    ~PluginLoader() = default;

    PluginLoader(const PluginLoader&) = delete;
    PluginLoader& operator=(const PluginLoader&) = delete;

    PluginValidationResult parsePluginJson(const std::string& jsonContent,
                                           const std::filesystem::path& filePath) const;
    bool validatePluginDefinition(const CacheDefinition& cache,
                                  std::vector<std::string>& errors) const;

    std::vector<CacheDefinition> loadedPlugins;
    std::vector<std::string> failedPlugins;
    std::vector<std::string> loadedPluginNames;
};
