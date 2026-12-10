#include "commands/ProfileCommand.hpp"

#include "core/Config.hpp"
#include "core/DeveloperProfiles.hpp"

#include <iostream>
#include <nlohmann/json.hpp>

namespace {
void writeSettings(nlohmann::json& json, const PolicySettings& settings)
{
    json = {{"includes", settings.includes}, {"excludes", settings.excludes},
            {"retention_seconds", settings.retentionSeconds}, {"minimum_age_seconds", settings.minimumAgeSeconds},
            {"max_cleanup_bytes", settings.maxCleanupBytes}, {"safety_level", settings.safetyLevel}};
}
}

int ProfileCommand::execute(const ParsedArgs& args)
{
    AppConfig config = ConfigLoader::load();
    const std::string action = args.targets.empty() ? "list" : args.targets.front();
    if (action == "list") {
        if (args.json) {
            nlohmann::json output = nlohmann::json::array();
            for (const auto& profile : builtInDeveloperProfiles())
                output.push_back({{"name", profile.name}, {"description", profile.description}, {"active", config.activeProfile == profile.name}});
            std::cout << output.dump(2) << '\n';
        } else {
            for (const auto& profile : builtInDeveloperProfiles())
                std::cout << (config.activeProfile == profile.name ? "* " : "  ") << profile.name << " - " << profile.description << '\n';
        }
        return 0;
    }
    if (action == "show") {
        if (args.targets.size() < 2) { std::cerr << "Usage: devclean profile show <name>\n"; return 1; }
        const auto* profile = findDeveloperProfile(args.targets[1]);
        if (profile == nullptr) { std::cerr << "Unknown developer profile: " << args.targets[1] << '\n'; return 1; }
        const auto overrideIt = config.profileOverrides.find(profile->name);
        const auto& settings = overrideIt == config.profileOverrides.end() ? profile->settings : overrideIt->second;
        if (args.json) {
            nlohmann::json output = {{"name", profile->name}, {"description", profile->description}, {"active", config.activeProfile == profile->name}};
            writeSettings(output["settings"], settings);
            std::cout << output.dump(2) << '\n';
        } else {
            std::cout << profile->name << " - " << profile->description << '\n';
            std::cout << "  safety: " << settings.safetyLevel << "\n  retention: " << settings.retentionSeconds
                      << " seconds\n  minimum age: " << settings.minimumAgeSeconds << " seconds\n";
        }
        return 0;
    }
    if (action == "apply") {
        if (args.targets.size() < 2) { std::cerr << "Usage: devclean profile apply <name>\n"; return 1; }
        const auto* profile = findDeveloperProfile(args.targets[1]);
        if (profile == nullptr) { std::cerr << "Unknown developer profile: " << args.targets[1] << '\n'; return 1; }
        config.activeProfile = profile->name;
        ConfigLoader::save(config);
        std::cout << "Applied profile " << profile->name << ". No files were deleted.\n";
        return 0;
    }
    if (action == "reset") {
        config.activeProfile.clear();
        ConfigLoader::save(config);
        std::cout << "Developer profile reset. No files were deleted.\n";
        return 0;
    }
    std::cerr << "Usage: devclean profile [list|show <name>|apply <name>|reset]\n";
    return 1;
}
