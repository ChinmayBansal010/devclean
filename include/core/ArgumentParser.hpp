#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ParsedArgs
{
    std::string command;
    std::vector<std::string> targets;
    std::vector<std::string> excludes;
    std::string category;
    std::string sort = "name";
    std::string reportFormat;
    std::string hashStrategy = "auto";
    uint64_t minSizeBytes = 0;
    uint64_t maxSizeBytes = 0;
    uint64_t targetSizeBytes = 0;
    uint64_t staleSeconds = 0;
    uint64_t watchIntervalSeconds = 60;
    uint64_t storageThresholdBytes = 0;
    uint64_t growthThresholdBytes = 0;
    bool activeOnly = false;
    bool reverse = false;
    bool json = false;
    bool verbose = false;
    bool dryRun = false;
    bool force = false;
    bool authorizeCleanup = false;
    bool ciMode = false;
    bool once = false;
    bool details = false;
    bool fullScan = false;
    bool incremental = false;
    bool noCache = false;
    std::size_t scanThreads = 0;
    bool safe = false;
    bool help = false;
    bool version = false;
    std::string operationId;
};

class ArgumentParser
{
public:
    static ParsedArgs parse(int argc, char* argv[]);
};
