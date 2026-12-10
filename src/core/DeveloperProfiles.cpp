#include "core/DeveloperProfiles.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace {
PolicySettings settings(std::vector<std::string> includes, uint64_t retention, uint64_t minimumAge,
                        std::string safety, std::string description)
{
    PolicySettings value;
    value.includes = std::move(includes);
    value.retentionSeconds = retention;
    value.minimumAgeSeconds = minimumAge;
    value.safetyLevel = std::move(safety);
    (void)description;
    return value;
}
}

const std::vector<DeveloperProfile>& builtInDeveloperProfiles()
{
    static const std::vector<DeveloperProfile> profiles = {
        {"cpp", "Conservative C/C++ build and package cache review", settings({"cpp", "build"}, 30ULL * 86400, 7ULL * 86400, "safe", "")},
        {"python", "Conservative Python and package cache review", settings({"python", "package managers"}, 14ULL * 86400, 7ULL * 86400, "safe", "")},
        {"rust", "Conservative Rust registry and build cache review", settings({"rust", "build"}, 30ULL * 86400, 14ULL * 86400, "safe", "")},
        {"android", "Conservative Android, Java and build cache review", settings({"java", "build"}, 21ULL * 86400, 14ULL * 86400, "safe", "")},
        {"java", "Conservative Java and build cache review", settings({"java", "build"}, 30ULL * 86400, 14ULL * 86400, "safe", "")},
        {"javascript", "Conservative JavaScript and package cache review", settings({"javascript", "package managers"}, 14ULL * 86400, 7ULL * 86400, "safe", "")},
        {"ml-ai", "Conservative ML/AI package, build and container cache review", settings({"python", "cpp", "containers"}, 45ULL * 86400, 21ULL * 86400, "safe", "")},
        {"general", "Conservative review across all configured cache categories", settings({}, 30ULL * 86400, 14ULL * 86400, "review", "")}
    };
    return profiles;
}

const DeveloperProfile* findDeveloperProfile(const std::string& name)
{
    auto normalized = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value;
    };
    const auto wanted = normalized(name);
    const auto it = std::find_if(builtInDeveloperProfiles().begin(), builtInDeveloperProfiles().end(), [&](const auto& profile) {
        return normalized(profile.name) == wanted;
    });
    return it == builtInDeveloperProfiles().end() ? nullptr : &*it;
}

PolicySettings effectiveProfileSettings(const AppConfig& config)
{
    PolicySettings result;
    if (const auto* profile = findDeveloperProfile(config.activeProfile)) result = profile->settings;
    const auto overrideIt = config.profileOverrides.find(config.activeProfile);
    if (overrideIt == config.profileOverrides.end()) return result;
    const auto& override = overrideIt->second;
    if (!override.includes.empty()) result.includes = override.includes;
    if (!override.excludes.empty()) result.excludes = override.excludes;
    if (override.retentionSeconds > 0) result.retentionSeconds = override.retentionSeconds;
    if (override.minimumAgeSeconds > 0) result.minimumAgeSeconds = override.minimumAgeSeconds;
    if (override.maxCleanupBytes > 0) result.maxCleanupBytes = override.maxCleanupBytes;
    if (!override.safetyLevel.empty()) result.safetyLevel = override.safetyLevel;
    return result;
}
