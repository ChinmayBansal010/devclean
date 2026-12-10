#include "commands/AnalyzeCommand.hpp"

#include "core/CacheInsights.hpp"
#include "core/Config.hpp"
#include "core/ScanHistory.hpp"
#include "platform/ToolDetector.hpp"
#include "scanner/ScannerEngine.hpp"
#include "utils/Formatter.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>
#include <iostream>
#include <map>
#include <nlohmann/json.hpp>
#include <sstream>

namespace {

struct AnalysisData
{
    std::vector<ScanResult> results;
    std::vector<ScanResult> foundCaches;
    std::vector<std::pair<std::string, uint64_t>> largestFolders;
    std::map<std::string, uint64_t> fileTypeBytes;
    std::map<std::string, uint64_t> categoryBytes;
    std::vector<std::pair<std::string, int64_t>> growth;
    std::vector<std::pair<std::string, uint64_t>> ages;
    std::vector<std::string> safeCaches;
    std::vector<std::string> largeCaches;
    std::vector<std::string> unusedCaches;
    std::vector<std::string> oldCaches;
    bool activeOnly = false;
    uint64_t minSizeBytes = 0;
    uint64_t maxSizeBytes = 0;
};

std::string normalize(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string escapeCsv(const std::string& value)
{
    std::string escaped;
    escaped.reserve(value.size() + 4);
    for (char ch : value)
    {
        if (ch == '"')
            escaped += '"';
        escaped += ch;
    }
    if (escaped.find_first_of(",\"\n") != std::string::npos)
        return '"' + escaped + '"';
    return escaped;
}

int64_t ageInDays(const ScanResult& result)
{
    if (result.age.count() <= 0)
        return 0;
    return std::chrono::duration_cast<std::chrono::hours>(result.age).count() / 24;
}

void applyFilters(std::vector<ScanResult>& results, const ParsedArgs& args)
{
    if (args.activeOnly)
    {
        results.erase(std::remove_if(results.begin(), results.end(), [](const ScanResult& result) {
            return !result.active;
        }), results.end());
    }

    if (args.minSizeBytes > 0)
    {
        results.erase(std::remove_if(results.begin(), results.end(), [&](const ScanResult& result) {
            return !result.found || result.bytes < args.minSizeBytes;
        }), results.end());
    }

    if (args.maxSizeBytes > 0)
    {
        results.erase(std::remove_if(results.begin(), results.end(), [&](const ScanResult& result) {
            return !result.found || result.bytes > args.maxSizeBytes;
        }), results.end());
    }
}

AnalysisData buildAnalysis(const std::vector<ScanResult>& results, const ParsedArgs& args)
{
    AnalysisData data;
    data.results = results;
    data.activeOnly = args.activeOnly;
    data.minSizeBytes = args.minSizeBytes;
    data.maxSizeBytes = args.maxSizeBytes;

    ToolDetector& detector = ToolDetector::getInstance();
    for (const auto& result : results)
    {
        if (!result.found)
        {
            data.unusedCaches.push_back(result.name);
            continue;
        }

        data.foundCaches.push_back(result);
        data.largestFolders.emplace_back(result.name, result.bytes);
        data.ages.emplace_back(result.name, static_cast<uint64_t>(std::max<int64_t>(0, ageInDays(result))));
        data.categoryBytes[result.category.empty() ? "misc" : result.category] += result.bytes;

        for (const auto& [type, bytes] : result.fileTypeBytes)
            data.fileTypeBytes[type] += bytes;

        if (result.growthBytes != 0)
            data.growth.emplace_back(result.name, result.growthBytes);

        const auto warnings = detector.getWarningsForCache(result.name);
        const bool isSafe = warnings.empty() && !result.active;
        if (isSafe)
            data.safeCaches.push_back(result.name);

        if (result.bytes >= 250ULL * 1024ULL * 1024ULL)
            data.largeCaches.push_back(result.name);

        if (ageInDays(result) >= 30)
            data.oldCaches.push_back(result.name);
    }

    std::sort(data.largestFolders.begin(), data.largestFolders.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.second > rhs.second;
    });

    std::sort(data.growth.begin(), data.growth.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.second > rhs.second;
    });

    std::sort(data.ages.begin(), data.ages.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.second > rhs.second;
    });

    return data;
}

void printMarkdownReport(const AnalysisData& data, const CacheInsights& insights)
{
    std::cout << "# devclean analysis\n\n";
    std::cout << "## Health\n";
    std::cout << "- score: " << insights.health.score << "/100 (" << insights.health.label << ")\n";
    std::cout << "- total usage: " << Formatter::formatBytes(insights.totalBytes) << "\n";
    std::cout << "- latest growth: " << (insights.latestGrowthBytes >= 0 ? "+" : "-")
              << Formatter::formatBytes(static_cast<uint64_t>(insights.latestGrowthBytes >= 0 ? insights.latestGrowthBytes : -insights.latestGrowthBytes))
              << " (" << (insights.latestGrowthPercent >= 0.0 ? "+" : "") << insights.latestGrowthPercent << "%)\n";
    if (!insights.health.factors.empty())
    {
        std::cout << "- factors: ";
        for (std::size_t i = 0; i < insights.health.factors.size(); ++i)
        {
            if (i > 0)
                std::cout << "; ";
            std::cout << insights.health.factors[i];
        }
        std::cout << "\n";
    }
    std::cout << "## Filters\n";
    std::cout << "- active-only: " << (data.activeOnly ? "true" : "false") << "\n";
    std::cout << "- minimum size: " << (data.minSizeBytes > 0 ? Formatter::formatBytes(data.minSizeBytes) : "none") << "\n";
    std::cout << "- maximum size: " << (data.maxSizeBytes > 0 ? Formatter::formatBytes(data.maxSizeBytes) : "none") << "\n\n";
    std::cout << "## Largest folders\n";
    for (const auto& [name, bytes] : data.largestFolders)
        std::cout << "- " << name << " - " << Formatter::formatBytes(bytes) << "\n";
    std::cout << "\n## Largest file types\n";
    for (const auto& [type, bytes] : data.fileTypeBytes)
        std::cout << "- " << type << " - " << Formatter::formatBytes(bytes) << "\n";
    std::cout << "\n## Cache age\n";
    for (const auto& [name, days] : data.ages)
        std::cout << "- " << name << " - " << days << " days\n";
    std::cout << "\n## Growth\n";
    for (const auto& [name, growth] : data.growth)
    {
        const std::string sign = growth >= 0 ? "+" : "-";
        std::cout << "- " << name << " - " << sign << Formatter::formatBytes(static_cast<uint64_t>(growth >= 0 ? growth : -growth)) << "\n";
    }
    std::cout << "\n## Recommendations\n";
    if (insights.recommendations.empty())
        std::cout << "- no strong cleanup recommendations at this time\n";
    else
    {
        for (std::size_t i = 0; i < std::min<std::size_t>(insights.recommendations.size(), 5); ++i)
        {
            const auto& recommendation = insights.recommendations[i];
            std::cout << "- " << recommendation.name << " - " << recommendation.reason << " (" << recommendation.action << ")\n";
        }
    }
    std::cout << "\n## Measured growth summaries\n";
    for (const auto& summary : insights.weeklyGrowth)
        std::cout << "- week " << summary.period << " - " << Formatter::formatSignedBytes(summary.measuredDeltaBytes)
                  << " (" << summary.samples << " measured samples)\n";
    std::cout << "\n## Anomalies\n";
    if (insights.anomalies.empty()) std::cout << "- none detected from available measurements\n";
    for (const auto& anomaly : insights.anomalies)
        std::cout << "- " << anomaly.name << " - " << anomaly.reason << " [" << anomaly.severity << "] " << anomaly.recommendedAction << "\n";
}

void printHtmlReport(const AnalysisData& data, const CacheInsights& insights)
{
    std::cout << "<html><body><h1>devclean analysis</h1>";
    std::cout << "<h2>Health</h2><ul>";
    std::cout << "<li>Score: " << insights.health.score << "/100 (" << insights.health.label << ")</li>";
    std::cout << "<li>Total usage: " << Formatter::formatBytes(insights.totalBytes) << "</li>";
    std::cout << "<li>Latest growth: " << (insights.latestGrowthBytes >= 0 ? "+" : "-")
              << Formatter::formatBytes(static_cast<uint64_t>(insights.latestGrowthBytes >= 0 ? insights.latestGrowthBytes : -insights.latestGrowthBytes))
              << " (" << (insights.latestGrowthPercent >= 0.0 ? "+" : "") << insights.latestGrowthPercent << "%)</li>";
    std::cout << "</ul>";
    std::cout << "<h2>Filters</h2><ul>";
    std::cout << "<li>Active-only: " << (data.activeOnly ? "true" : "false") << "</li>";
    std::cout << "<li>Minimum size: " << (data.minSizeBytes > 0 ? Formatter::formatBytes(data.minSizeBytes) : "none") << "</li>";
    std::cout << "<li>Maximum size: " << (data.maxSizeBytes > 0 ? Formatter::formatBytes(data.maxSizeBytes) : "none") << "</li>";
    std::cout << "</ul><h2>Largest folders</h2><ul>";
    for (const auto& [name, bytes] : data.largestFolders)
        std::cout << "<li>" << name << " - " << Formatter::formatBytes(bytes) << "</li>";
    std::cout << "</ul><h2>Largest file types</h2><ul>";
    for (const auto& [type, bytes] : data.fileTypeBytes)
        std::cout << "<li>" << type << " - " << Formatter::formatBytes(bytes) << "</li>";
    std::cout << "</ul><h2>Recommendations</h2><ul>";
    if (insights.recommendations.empty())
        std::cout << "<li>No strong cleanup recommendations at this time</li>";
    else
    {
        for (std::size_t i = 0; i < std::min<std::size_t>(insights.recommendations.size(), 5); ++i)
        {
            const auto& recommendation = insights.recommendations[i];
            std::cout << "<li>" << recommendation.name << " - " << recommendation.reason << " (" << recommendation.action << ")</li>";
        }
    }
    std::cout << "</ul></body></html>\n";
}

void printCsvReport(const AnalysisData& data, const CacheInsights& insights)
{
    std::cout << "section,name,value\n";
    std::cout << "filter,active_only," << (data.activeOnly ? "true" : "false") << '\n';
    std::cout << "filter,min_size_bytes," << data.minSizeBytes << '\n';
    std::cout << "filter,max_size_bytes," << data.maxSizeBytes << '\n';
    std::cout << "health,score," << insights.health.score << '\n';
    std::cout << "health,label," << escapeCsv(insights.health.label) << '\n';
    std::cout << "trend,latest_growth_bytes," << insights.latestGrowthBytes << '\n';
    std::cout << "trend,latest_growth_percent," << insights.latestGrowthPercent << '\n';
    for (const auto& [name, bytes] : data.largestFolders)
        std::cout << "largest_folder," << escapeCsv(name) << ',' << bytes << '\n';
    for (const auto& [type, bytes] : data.fileTypeBytes)
        std::cout << "file_type," << escapeCsv(type) << ',' << bytes << '\n';
    for (const auto& [name, days] : data.ages)
        std::cout << "age," << escapeCsv(name) << ',' << days << '\n';
}

void printJsonReport(const AnalysisData& data, const CacheInsights& insights)
{
    nlohmann::json payload = nlohmann::json::object();
    payload["filters"] = {
        {"active_only", data.activeOnly},
        {"min_size_bytes", data.minSizeBytes},
        {"max_size_bytes", data.maxSizeBytes}
    };
    payload["largest_folders"] = nlohmann::json::array();
    for (const auto& [name, bytes] : data.largestFolders)
        payload["largest_folders"].push_back({{"name", name}, {"bytes", bytes}});
    payload["largest_file_types"] = nlohmann::json::array();
    for (const auto& [type, bytes] : data.fileTypeBytes)
        payload["largest_file_types"].push_back({{"name", type}, {"bytes", bytes}});
    payload["cache_age"] = nlohmann::json::array();
    for (const auto& [name, days] : data.ages)
        payload["cache_age"].push_back({{"name", name}, {"days", days}});
    payload["growth"] = nlohmann::json::array();
    for (const auto& [name, growth] : data.growth)
        payload["growth"].push_back({{"name", name}, {"bytes", growth}});
    payload["health"] = {
        {"score", insights.health.score},
        {"label", insights.health.label},
        {"factors", insights.health.factors}
    };
    payload["trend"] = {
        {"latest_growth_bytes", insights.latestGrowthBytes},
        {"latest_growth_percent", insights.latestGrowthPercent},
        {"average_growth_bytes", insights.averageGrowthBytes}
    };
    auto growthJson = [](const std::vector<GrowthSummary>& summaries) {
        nlohmann::json value = nlohmann::json::array();
        for (const auto& summary : summaries)
            value.push_back({{"period", summary.period}, {"measured_bytes", summary.measuredBytes},
                             {"measured_delta_bytes", summary.measuredDeltaBytes},
                             {"measured_growth_percent", summary.measuredGrowthPercent}, {"samples", summary.samples}});
        return value;
    };
    payload["growth_summaries"] = { {"daily", growthJson(insights.dailyGrowth)},
                                     {"weekly", growthJson(insights.weeklyGrowth)},
                                     {"monthly", growthJson(insights.monthlyGrowth)} };
    payload["category_comparison"] = nlohmann::json::array();
    for (const auto& [category, bytes] : insights.categoryBytes)
        payload["category_comparison"].push_back({{"category", category}, {"measured_bytes", bytes}});
    payload["category_growth"] = nlohmann::json::array();
    for (const auto& [category, bytes] : insights.categoryGrowth)
        payload["category_growth"].push_back({{"category", category}, {"measured_delta_bytes", bytes}});
    payload["forecast"] = {
        {"available", insights.forecast.available}, {"estimated", insights.forecast.estimated},
        {"daily_growth_bytes", insights.forecast.dailyGrowthBytes}, {"confidence", insights.forecast.confidence},
        {"threshold_bytes", insights.forecast.thresholdBytes}, {"estimated_days_to_threshold", insights.forecast.estimatedDaysToThreshold},
        {"basis", insights.forecast.basis}, {"warning", insights.forecast.warning}
    };
    payload["anomalies"] = nlohmann::json::array();
    for (const auto& anomaly : insights.anomalies)
        payload["anomalies"].push_back({{"name", anomaly.name}, {"reason", anomaly.reason},
                                         {"observed_bytes", anomaly.observedBytes}, {"baseline_bytes", anomaly.baselineBytes},
                                         {"delta_bytes", anomaly.deltaBytes}, {"severity", anomaly.severity},
                                         {"confidence", anomaly.confidence}, {"recommended_action", anomaly.recommendedAction},
                                         {"measured", anomaly.measured}});
    payload["history"] = nlohmann::json::array();
    for (const auto& point : insights.history)
    {
        payload["history"].push_back({
            {"timestamp", point.label},
            {"total_bytes", point.totalBytes},
            {"delta_bytes", point.deltaBytes}
        });
    }
    payload["recommendations"] = nlohmann::json::object();
    payload["recommendations"]["safe"] = data.safeCaches;
    payload["recommendations"]["large"] = data.largeCaches;
    payload["recommendations"]["unused"] = data.unusedCaches;
    payload["recommendations"]["old"] = data.oldCaches;
    payload["recommendation_items"] = nlohmann::json::array();
    for (const auto& recommendation : insights.recommendations)
    {
        payload["recommendation_items"].push_back({
            {"name", recommendation.name},
            {"reason", recommendation.reason},
            {"action", recommendation.action},
            {"bytes", recommendation.bytes},
            {"growth_bytes", recommendation.growthBytes},
            {"priority", recommendation.priority},
            {"safe", recommendation.safe},
            {"reclaimable_bytes", recommendation.reclaimableBytes},
            {"regeneration_count", recommendation.regenerationCount},
            {"safety_classification", recommendation.safetyClassification},
            {"estimated", recommendation.estimated},
            {"policy_rule", recommendation.policyRule},
            {"policy_selected", recommendation.policySelected},
            {"policy_exclusion", recommendation.policyExclusion},
            {"safety_checks", recommendation.safetyChecks}
        });
    }
    std::cout << payload.dump(2) << '\n';
}

} // namespace

int AnalyzeCommand::execute(const ParsedArgs& args)
{
    AppConfig config = ConfigLoader::load();
    ScannerEngine engine;
    auto results = engine.scan(args.targets, config);
    applyFilters(results, args);
    ScanHistory::getInstance().recordScan(results);
    auto analysis = buildAnalysis(results, args);
    CacheInsights insights = buildCacheInsights(results, ScanHistory::getInstance().getHistory(6), config);

    if (!args.reportFormat.empty())
    {
        const std::string format = normalize(args.reportFormat);
        if (format == "markdown")
            printMarkdownReport(analysis, insights);
        else if (format == "html")
            printHtmlReport(analysis, insights);
        else if (format == "csv")
            printCsvReport(analysis, insights);
        else if (format == "json")
            printJsonReport(analysis, insights);
        else
            std::cout << "Unsupported report format: " << args.reportFormat << '\n';
        return 0;
    }

    std::cout << "\nAnalysis\n";
    std::cout << "--------\n";
    std::cout << "Health score: " << insights.health.score << "/100 (" << insights.health.label << ")\n";
    std::cout << "Total usage: " << Formatter::formatBytes(insights.totalBytes) << '\n';
    std::cout << "Latest growth: "
              << (insights.latestGrowthBytes >= 0 ? "+" : "-")
              << Formatter::formatBytes(static_cast<uint64_t>(insights.latestGrowthBytes >= 0 ? insights.latestGrowthBytes : -insights.latestGrowthBytes))
              << " (" << (insights.latestGrowthPercent >= 0.0 ? "+" : "") << insights.latestGrowthPercent << "%)\n";
    if (!insights.recommendations.empty())
        std::cout << "Top recommendation: " << insights.recommendations.front().name << " - " << insights.recommendations.front().action << '\n';
    std::cout << "Filters: ";
    if (!args.activeOnly && args.minSizeBytes == 0 && args.maxSizeBytes == 0)
        std::cout << "none\n";
    else
    {
        bool needsSeparator = false;
        if (args.activeOnly)
        {
            std::cout << "active-only";
            needsSeparator = true;
        }
        if (args.minSizeBytes > 0)
        {
            if (needsSeparator)
                std::cout << ", ";
            std::cout << "min=" << Formatter::formatBytes(args.minSizeBytes);
            needsSeparator = true;
        }
        if (args.maxSizeBytes > 0)
        {
            if (needsSeparator)
                std::cout << ", ";
            std::cout << "max=" << Formatter::formatBytes(args.maxSizeBytes);
        }
        std::cout << '\n';
    }
    std::cout << "Largest folders:\n";
    for (std::size_t i = 0; i < std::min<std::size_t>(analysis.largestFolders.size(), 8); ++i)
        std::cout << "- " << analysis.largestFolders[i].first << " : " << Formatter::formatBytes(analysis.largestFolders[i].second) << '\n';
    std::cout << "\nLargest file types:\n";
    for (const auto& [type, bytes] : analysis.fileTypeBytes)
        std::cout << "- " << type << " : " << Formatter::formatBytes(bytes) << '\n';
    std::cout << "\nCache age:\n";
    for (std::size_t i = 0; i < std::min<std::size_t>(analysis.ages.size(), 8); ++i)
        std::cout << "- " << analysis.ages[i].first << " : " << analysis.ages[i].second << " days\n";
    std::cout << "\nGrowth:\n";
    if (analysis.growth.empty())
        std::cout << "- no historical growth data available yet\n";
    else
        for (const auto& [name, growth] : analysis.growth)
        {
            const std::string sign = growth >= 0 ? "+" : "-";
            std::cout << "- " << name << " : " << sign << Formatter::formatBytes(static_cast<uint64_t>(growth >= 0 ? growth : -growth)) << '\n';
        }
    std::cout << "\nRecommendations:\n";
    if (analysis.safeCaches.empty() && analysis.largeCaches.empty() && analysis.unusedCaches.empty() && analysis.oldCaches.empty())
        std::cout << "- no recommendations at this time\n";
    else
    {
        if (!analysis.safeCaches.empty())
            std::cout << "- safe caches: " << analysis.safeCaches.front() << (analysis.safeCaches.size() > 1 ? " ..." : "") << '\n';
        if (!analysis.largeCaches.empty())
            std::cout << "- large caches: " << analysis.largeCaches.front() << (analysis.largeCaches.size() > 1 ? " ..." : "") << '\n';
        if (!analysis.unusedCaches.empty())
            std::cout << "- unused caches: " << analysis.unusedCaches.front() << (analysis.unusedCaches.size() > 1 ? " ..." : "") << '\n';
        if (!analysis.oldCaches.empty())
            std::cout << "- old caches: " << analysis.oldCaches.front() << (analysis.oldCaches.size() > 1 ? " ..." : "") << '\n';
    }

    return 0;
}
