#include "commands/HistoryCommand.hpp"

#include "engine/CleanupManifest.hpp"

#include <iostream>
#include <nlohmann/json.hpp>

int HistoryCommand::execute(const ParsedArgs& args)
{
    std::string error;
    const auto manifests = listCleanupManifests(&error);
    if (!error.empty() && manifests.empty())
    {
        std::cerr << "Unable to read cleanup history: " << error << '\n';
        return 1;
    }
    if (args.json)
    {
        nlohmann::json output = nlohmann::json::array();
        for (const auto& manifest : manifests)
        {
            nlohmann::json item = {{"operation_id", manifest.operationId}, {"created_at", manifest.createdAt},
                                    {"status", cleanupOperationStatusName(manifest.status)},
                                    {"recoverable", manifest.recoverable}, {"error", manifest.error},
                                    {"targets", manifest.entries.size()}};
            if (args.details)
            {
                item["entries"] = nlohmann::json::array();
                for (const auto& entry : manifest.entries)
                    item["entries"].push_back({{"cache", entry.cache}, {"original_path", entry.originalPath},
                                                {"bytes", entry.bytes}, {"files", entry.files},
                                                {"status", entry.status}, {"recoverable", entry.recoverable},
                                                {"error", entry.error}});
            }
            output.push_back(std::move(item));
        }
        std::cout << output.dump(2) << '\n';
        return 0;
    }
    if (manifests.empty())
    {
        std::cout << "No cleanup operations recorded.\n";
        return 0;
    }
    for (const auto& manifest : manifests)
    {
        std::cout << manifest.operationId << "  " << manifest.createdAt << "  "
                  << cleanupOperationStatusName(manifest.status)
                  << (manifest.recoverable ? "  recoverable" : "  irreversible") << '\n';
        if (args.details)
            for (const auto& entry : manifest.entries)
                std::cout << "  " << entry.cache << "  " << entry.originalPath << "  "
                          << entry.bytes << " bytes  " << entry.status
                          << (entry.error.empty() ? "" : "  " + entry.error) << '\n';
    }
    return 0;
}
