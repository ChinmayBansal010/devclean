#include "commands/CiCommand.hpp"

#include "commands/CleanCommand.hpp"
#include "core/Application.hpp"
#include "core/CacheInsights.hpp"
#include "core/Config.hpp"
#include "core/ScanHistory.hpp"
#include "scanner/ScannerEngine.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <nlohmann/json.hpp>
#include <thread>

namespace {
ScanOptions options(const ParsedArgs& args)
{
    ScanOptions result;
    result.mode = args.noCache ? ScanMode::noCache : (args.incremental && !args.fullScan ? ScanMode::incremental : ScanMode::full);
    result.workerCount = args.scanThreads;
    return result;
}

nlohmann::json scanJson(const std::vector<ScanResult>& results, const ScannerEngine& scanner, const std::string& command)
{
    const auto& metrics = scanner.lastMetrics();
    nlohmann::json output = {{"command", command}, {"ok", metrics.filesystemErrors == 0}, {"exit_code", metrics.filesystemErrors == 0 ? 0 : 1}, {"results", nlohmann::json::array()}};
    uint64_t totalBytes = 0; std::size_t found = 0;
    for (const auto& result : results) {
        if (result.found) { ++found; totalBytes += result.bytes; }
        output["results"].push_back({{"name", result.name}, {"category", result.category}, {"path", result.location.string()}, {"found", result.found}, {"bytes", result.bytes}, {"files", result.files}, {"active", result.active}, {"error", result.error}});
    }
    output["summary"] = {{"cache_count", results.size()}, {"found_count", found}, {"total_bytes", totalBytes}};
    output["metrics"] = {{"duration_ms", metrics.durationMilliseconds}, {"files_visited", metrics.filesVisited}, {"directories_visited", metrics.directoriesVisited}, {"bytes_inspected", metrics.bytesInspected}, {"filesystem_errors", metrics.filesystemErrors}, {"worker_count", metrics.workerCount}};
    return output;
}

int runWatch(const ParsedArgs& args)
{
    AppConfig config = ConfigLoader::load();
    ScannerEngine scanner;
    do {
        const auto results = scanner.scan(args.targets, config, options(args));
        ScanHistory::getInstance().recordScan(results);
        uint64_t total = 0; int64_t growth = 0;
        for (const auto& result : results) { if (result.found) total += result.bytes; growth += result.growthBytes; }
        const bool threshold = (args.storageThresholdBytes > 0 && total >= args.storageThresholdBytes) || (args.growthThresholdBytes > 0 && growth >= static_cast<int64_t>(args.growthThresholdBytes));
        if (args.json) {
            auto output = scanJson(results, scanner, "watch");
            output["alert"] = threshold;
            output["total_bytes"] = total;
            output["growth_bytes"] = growth;
            std::cout << output.dump() << '\n';
        } else {
            std::cout << "watch: " << total << " bytes, growth " << growth << (threshold ? " [threshold exceeded]" : "") << '\n';
        }
        if (args.once) return threshold ? 2 : 0;
        for (uint64_t elapsed = 0; elapsed < std::max<uint64_t>(1, args.watchIntervalSeconds) && !Application::isInterrupted(); ++elapsed)
            std::this_thread::sleep_for(std::chrono::seconds(1));
    } while (!Application::isInterrupted());
    return 130;
}
}

int CiCommand::execute(const ParsedArgs& args)
{
    if (args.command == "watch") return runWatch(args);
    if (args.targets.empty()) { std::cerr << "Usage: devclean ci [scan|analyze|report|clean] ...\n"; return 2; }
    const std::string action = args.targets.front();
    if (action == "clean") {
        ParsedArgs cleanArgs = args;
        cleanArgs.targets.erase(cleanArgs.targets.begin());
        cleanArgs.command = "clean";
        cleanArgs.ciMode = true;
        cleanArgs.json = true;
        if (!cleanArgs.dryRun && !cleanArgs.authorizeCleanup) {
            std::cout << R"({"command":"ci clean","ok":false,"exit_code":2,"error":"destructive CI cleanup requires --authorize-cleanup; use --dry-run for preview"})" << '\n';
            return 2;
        }
        cleanArgs.force = true;
        return CleanCommand{}.execute(cleanArgs);
    }
    if (action == "watch") {
        ParsedArgs watchArgs = args;
        watchArgs.targets.erase(watchArgs.targets.begin());
        return runWatch(watchArgs);
    }
    AppConfig config = ConfigLoader::load();
    ScannerEngine scanner;
    ParsedArgs scanArgs = args;
    scanArgs.targets.erase(scanArgs.targets.begin());
    const auto results = scanner.scan(scanArgs.targets, config, options(args));
    ScanHistory::getInstance().recordScan(results);
    if (action == "scan") {
        const auto output = scanJson(results, scanner, "ci scan");
        std::cout << output.dump(2) << '\n';
        return output["exit_code"].get<int>();
    }
    if (action == "analyze" || action == "report") {
        const auto insights = buildCacheInsights(results, ScanHistory::getInstance().getHistory(6), config);
        nlohmann::json output = {{"command", "ci " + action}, {"ok", true}, {"exit_code", 0}, {"total_bytes", insights.totalBytes}, {"found_count", insights.foundCount}, {"health", {{"score", insights.health.score}, {"label", insights.health.label}}}, {"forecast", {{"available", insights.forecast.available}, {"estimated", insights.forecast.estimated}, {"warning", insights.forecast.warning}}}, {"recommendations", nlohmann::json::array()}};
        for (const auto& recommendation : insights.recommendations) output["recommendations"].push_back({{"name", recommendation.name}, {"bytes", recommendation.bytes}, {"reason", recommendation.reason}, {"action", recommendation.action}, {"safe", recommendation.safe}, {"policy_rule", recommendation.policyRule}, {"policy_selected", recommendation.policySelected}});
        std::cout << output.dump(2) << '\n';
        return 0;
    }
    std::cerr << "Unknown CI action: " << action << '\n';
    return 2;
}
