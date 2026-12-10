#include "scanner/PluginLoader.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>

int main()
{
    const auto root = std::filesystem::temp_directory_path() / ("devclean-plugin-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    const auto valid = root / "valid.json";
    std::ofstream(valid) << R"({"plugin":{"id":"sample","displayName":"Sample","version":"1.0.0","supportedApiVersions":["2"],"supportedPlatforms":["linux"],"requiredCapabilities":["cache-discovery"],"safetyClassification":"conservative"},"caches":[{"name":"sample-cache","category":"build","description":"sample","linuxPath":"/tmp/sample-cache"}]})";
    const auto legacy = root / "legacy.json";
    std::ofstream(legacy) << R"({"name":"legacy-cache","category":"build","description":"legacy","path":"/tmp/legacy-cache"})";
    const auto invalid = root / "invalid.json";
    std::ofstream(invalid) << R"({"plugin":{"id":"bad","displayName":"Bad","version":"1","supportedApiVersions":["1"],"requiredCapabilities":["filesystem-delete"],"safetyClassification":"aggressive"},"caches":[{"name":"bad-cache","category":"build","path":"relative"}]})";

    const auto& loader = PluginLoader::getInstance();
    assert(loader.validatePluginFile(valid).valid);
    assert(loader.validatePluginFile(legacy).valid);
    const auto bad = loader.validatePluginFile(invalid);
    assert(!bad.valid && !bad.errors.empty());
    std::filesystem::remove_all(root);
    return 0;
}
