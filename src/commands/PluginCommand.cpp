#include "commands/PluginCommand.hpp"

#include "core/Config.hpp"
#include "scanner/PluginLoader.hpp"

#include <algorithm>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {
void descriptorJson(nlohmann::json& output, const PluginDescriptor& plugin, const AppConfig& config)
{
    output = {{"id", plugin.id}, {"display_name", plugin.displayName}, {"version", plugin.version},
              {"author", plugin.author}, {"description", plugin.description}, {"api_versions", plugin.supportedApiVersions},
              {"platforms", plugin.supportedPlatforms}, {"capabilities", plugin.capabilities},
              {"safety_classification", plugin.safetyClassification}, {"path", plugin.filePath.string()},
              {"integrity", plugin.integrity}, {"legacy", plugin.legacy}, {"cache_count", plugin.cacheCount},
              {"enabled", std::find(config.disabledPlugins.begin(), config.disabledPlugins.end(), plugin.id) == config.disabledPlugins.end()}};
}
}

int PluginCommand::execute(const ParsedArgs& args)
{
    const std::string action = args.targets.empty() ? "list" : args.targets.front();
    auto& loader = PluginLoader::getInstance();
    const AppConfig config = ConfigLoader::load();
    if (action == "validate") {
        if (args.targets.size() < 2) { std::cerr << "Usage: devclean plugin validate <path>\n"; return 1; }
        const auto result = loader.validatePluginFile(args.targets[1]);
        if (args.json) {
            nlohmann::json output = {{"valid", result.valid}, {"errors", result.errors}, {"warnings", result.warnings}};
            if (result.valid) descriptorJson(output["plugin"], result.descriptor, config);
            std::cout << output.dump(2) << '\n';
        } else {
            if (result.valid) std::cout << "Valid plugin: " << result.descriptor.id << " " << result.descriptor.version << '\n';
            else { std::cout << "Invalid plugin\n"; for (const auto& error : result.errors) std::cout << "  error: " << error << '\n'; }
        }
        return result.valid ? 0 : 1;
    }
    const auto plugins = loader.listPlugins();
    if (action == "list") {
        if (args.json) {
            nlohmann::json output = nlohmann::json::array();
            for (const auto& plugin : plugins) { nlohmann::json item; descriptorJson(item, plugin, config); output.push_back(std::move(item)); }
            std::cout << output.dump(2) << '\n';
        } else if (plugins.empty()) std::cout << "No valid plugins installed.\n";
        else for (const auto& plugin : plugins) std::cout << plugin.id << " " << plugin.version << (std::find(config.disabledPlugins.begin(), config.disabledPlugins.end(), plugin.id) == config.disabledPlugins.end() ? " enabled" : " disabled") << '\n';
        return 0;
    }
    if (action == "info") {
        if (args.targets.size() < 2) { std::cerr << "Usage: devclean plugin info <id>\n"; return 1; }
        const auto it = std::find_if(plugins.begin(), plugins.end(), [&](const auto& plugin) { return plugin.id == args.targets[1]; });
        if (it == plugins.end()) { std::cerr << "Plugin not found or invalid: " << args.targets[1] << '\n'; return 1; }
        if (args.json) { nlohmann::json output; descriptorJson(output, *it, config); std::cout << output.dump(2) << '\n'; }
        else std::cout << it->id << " - " << it->displayName << "\nVersion: " << it->version << "\nAuthor: " << it->author << "\nDescription: " << it->description << "\nCapabilities: " << (it->capabilities.empty() ? "none" : it->capabilities.front()) << "\nIntegrity: " << it->integrity << '\n';
        return 0;
    }
    if (action == "enable" || action == "disable") {
        if (args.targets.size() < 2) { std::cerr << "Usage: devclean plugin " << action << " <id>\n"; return 1; }
        std::string error;
        if (!loader.setPluginEnabled(args.targets[1], action == "enable", error)) { std::cerr << error << '\n'; return 1; }
        std::cout << "Plugin " << args.targets[1] << ' ' << (action == "enable" ? "enabled" : "disabled") << ".\n";
        return 0;
    }
    std::cerr << "Usage: devclean plugin [list|info <id>|validate <path>|enable <id>|disable <id>]\n";
    return 1;
}
