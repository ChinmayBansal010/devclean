#include "commands/RestoreCommand.hpp"

#include "engine/CleanupManifest.hpp"

#include <iostream>

int RestoreCommand::execute(const ParsedArgs& args)
{
    if (args.operationId.empty())
    {
        std::cerr << "Usage: devclean restore <operation-id> [--force]\n";
        return 2;
    }
    CleanupManifest manifest;
    std::string error;
    if (!loadCleanupManifest(args.operationId, manifest, &error))
    {
        std::cerr << "Unable to load cleanup operation: " << error << '\n';
        return 1;
    }
    if (!restoreCleanupManifest(manifest, args.force, &error))
    {
        std::cerr << "Restore incomplete: " << (error.empty() ? "one or more entries could not be restored" : error) << '\n';
        return 1;
    }
    std::cout << "Restored cleanup operation " << manifest.operationId << ".\n";
    return 0;
}
