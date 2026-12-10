#include "core/CacheInsights.hpp"

#include "core/CleanupPolicy.hpp"
#include "core/PolicyEngine.hpp"
#include "platform/Filesystem.hpp"
#include "utils/Formatter.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <limits>
#include <ctime>
#include <cstdio>
#include <map>
#include <numeric>

namespace {

constexpr uint64_t KB = 1024ULL;
constexpr uint64_t MB = KB * 1024ULL;
constexpr uint64_t GB = MB * 1024ULL;
constexpr uint64_t TB = GB * 1024ULL;

int penaltyForTotalBytes(uint64_t totalBytes)
{
    if (totalBytes >= 1ULL * TB) return 40;
    if (totalBytes >= 512ULL * GB) return 35;
    if (totalBytes >= 256ULL * GB) return 30;
    if (totalBytes >= 128ULL * GB) return 26;
    if (totalBytes >= 64ULL * GB) return 22;
    if (totalBytes >= 32ULL * GB) return 18;
    if (totalBytes >= 16ULL * GB) return 14;
    if (totalBytes >= 8ULL * GB) return 10;
    if (totalBytes >= 4ULL * GB) return 6;
    if (totalBytes >= 2ULL * GB) return 3;
    return 0;
}

int penaltyForGrowth(int64_t growthBytes)
{
    if (growthBytes <= 0) return 0;
    if (growthBytes >= static_cast<int64_t>(8ULL * GB)) return 20;
    if (growthBytes >= static_cast<int64_t>(4ULL * GB)) return 16;
    if (growthBytes >= static_cast<int64_t>(2ULL * GB)) return 12;
    if (growthBytes >= static_cast<int64_t>(1ULL * GB)) return 8;
    if (growthBytes >= static_cast<int64_t>(512ULL * MB)) return 5;
    if (growthBytes >= static_cast<int64_t>(256ULL * MB)) return 3;
    return 1;
}

int penaltyForAge(uint64_t ageDays)
{
    if (ageDays >= 365) return 5;
    if (ageDays >= 180) return 4;
    if (ageDays >= 90) return 3;
    if (ageDays >= 30) return 1;
    return 0;
}

std::string formatSignedBytes(int64_t bytes)
{
    const std::string sign = bytes >= 0 ? "+" : "-";
    const uint64_t magnitude = static_cast<uint64_t>(bytes >= 0 ? bytes : -bytes);
    return sign + Formatter::formatBytes(magnitude);
}

uint64_t ageDays(const ScanResult& result)
{
    if (result.age.count() <= 0)
        return 0;
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::hours>(result.age).count() / 24);
}

CacheRecommendation makeRecommendation(const ScanResult& result, int priority, std::string reason, std::string action, bool safe,
                                       std::size_t regenerationCount = 0)
{
    CacheRecommendation recommendation;
    recommendation.name = result.name;
    recommendation.bytes = result.bytes;
    recommendation.growthBytes = result.growthBytes;
    recommendation.priority = priority;
    recommendation.reason = std::move(reason);
    recommendation.action = std::move(action);
    recommendation.safe = safe;
    recommendation.regenerationCount = regenerationCount;
    recommendation.safetyClassification = safe ? "review-safe" : (result.active || result.hasWarnings() ? "protected-review" : "review-required");
    return recommendation;
}

struct PeriodAccumulator
{
    std::string label;
    uint64_t newestBytes = 0;
    uint64_t oldestBytes = 0;
    std::chrono::system_clock::time_point newest{};
    std::chrono::system_clock::time_point oldest{};
    std::size_t samples = 0;
};

std::tm utcTime(std::chrono::system_clock::time_point timestamp)
{
    const auto time = std::chrono::system_clock::to_time_t(timestamp);
    std::tm result{};
#ifdef _WIN32
    gmtime_s(&result, &time);
#else
    gmtime_r(&time, &result);
#endif
    return result;
}

std::string periodLabel(std::chrono::system_clock::time_point timestamp, const char* kind)
{
    const auto time = utcTime(timestamp);
    char buffer[32]{};
    if (std::string(kind) == "daily")
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &time);
    else if (std::string(kind) == "monthly")
        std::strftime(buffer, sizeof(buffer), "%Y-%m", &time);
    else
        std::snprintf(buffer, sizeof(buffer), "%04d-W%02d", time.tm_year + 1900, time.tm_yday / 7 + 1);
    return buffer;
}

std::vector<GrowthSummary> buildGrowthSummaries(const std::vector<ScanSnapshot>& history, const char* kind)
{
    std::map<std::string, PeriodAccumulator> grouped;
    for (const auto& snapshot : history)
    {
        const auto label = periodLabel(snapshot.timestamp, kind);
        auto& entry = grouped[label];
        entry.label = label;
        if (entry.samples == 0 || snapshot.timestamp > entry.newest)
        {
            entry.newest = snapshot.timestamp;
            entry.newestBytes = snapshot.totalBytes;
        }
        if (entry.samples == 0 || snapshot.timestamp < entry.oldest)
        {
            entry.oldest = snapshot.timestamp;
            entry.oldestBytes = snapshot.totalBytes;
        }
        ++entry.samples;
    }
    std::vector<GrowthSummary> summaries;
    for (const auto& [label, entry] : grouped)
    {
        GrowthSummary summary;
        summary.period = label;
        summary.measuredBytes = entry.newestBytes;
        summary.measuredDeltaBytes = static_cast<int64_t>(entry.newestBytes) - static_cast<int64_t>(entry.oldestBytes);
        summary.measuredGrowthPercent = entry.oldestBytes == 0 ? 0.0 :
            static_cast<double>(summary.measuredDeltaBytes) * 100.0 / static_cast<double>(entry.oldestBytes);
        summary.samples = entry.samples;
        summaries.push_back(std::move(summary));
    }
    std::reverse(summaries.begin(), summaries.end());
    return summaries;
}

uint64_t meanBytes(const std::vector<uint64_t>& values)
{
    if (values.empty()) return 0;
    const long double total = std::accumulate(values.begin(), values.end(), static_cast<long double>(0));
    return static_cast<uint64_t>(total / static_cast<long double>(values.size()));
}

std::size_t positiveGrowthCount(const std::string& name, const std::vector<ScanSnapshot>& history)
{
    std::size_t count = 0;
    for (std::size_t index = 0; index + 1 < history.size(); ++index)
    {
        const auto current = std::find_if(history[index].results.begin(), history[index].results.end(), [&](const auto& result) { return result.name == name; });
        const auto previous = std::find_if(history[index + 1].results.begin(), history[index + 1].results.end(), [&](const auto& result) { return result.name == name; });
        if (current != history[index].results.end() && previous != history[index + 1].results.end() && current->bytes > previous->bytes)
            ++count;
    }
    return count;
}

void addAnomaly(CacheInsights& insights, const ScanResult& result, const std::vector<ScanSnapshot>& history,
                std::string reason, uint64_t baseline, int64_t delta, std::string severity, double confidence, std::string action)
{
    StorageAnomaly anomaly;
    anomaly.name = result.name;
    anomaly.reason = std::move(reason);
    anomaly.observedBytes = result.bytes;
    anomaly.baselineBytes = baseline;
    anomaly.deltaBytes = delta;
    anomaly.severity = std::move(severity);
    anomaly.confidence = confidence;
    anomaly.recommendedAction = std::move(action);
    anomaly.measured = true;
    insights.anomalies.push_back(std::move(anomaly));
    (void)history;
}

}

std::string cacheHealthLabel(int score)
{
    if (score >= 90) return "Excellent";
    if (score >= 75) return "Healthy";
    if (score >= 60) return "Watch";
    if (score >= 40) return "At risk";
    return "Critical";
}

CacheInsights buildCacheInsights(const std::vector<ScanResult>& results,
                                 const std::vector<ScanSnapshot>& history)
{
    return buildCacheInsights(results, history, AppConfig{});
}

CacheInsights buildCacheInsights(const std::vector<ScanResult>& results,
                                 const std::vector<ScanSnapshot>& history,
                                 const AppConfig& config)
{
    CacheInsights insights;
    PolicyEngine policy(config);
    std::vector<CacheRecommendation> recommendations;

    for (const auto& result : results)
    {
        if (!result.isUsable())
            continue;

        insights.foundCount += 1;
        insights.totalBytes += result.bytes;
        insights.totalFiles += result.files;
        insights.totalDirectories += result.directories;
        insights.activeCount += result.active ? 1 : 0;
        insights.warningCount += result.warnings.size();
        insights.largestCaches.emplace_back(result.name, result.bytes);
        const std::string category = result.category.empty() ? "misc" : result.category;
        auto categoryIt = std::find_if(insights.categoryBytes.begin(), insights.categoryBytes.end(), [&](const auto& item) { return item.first == category; });
        if (categoryIt == insights.categoryBytes.end()) insights.categoryBytes.emplace_back(category, result.bytes);
        else categoryIt->second += result.bytes;

        if (result.growthBytes != 0)
            insights.cacheGrowth.emplace_back(result.name, result.growthBytes);

        const uint64_t currentAgeDays = ageDays(result);
        const bool safe = isCleanupSafe(result);

        const std::size_t regenerationCount = positiveGrowthCount(result.name, history);
        if (regenerationCount >= 3 && result.bytes >= 250ULL * MB)
            recommendations.push_back(makeRecommendation(result, 92, "cache grew in " + std::to_string(regenerationCount) + " measured historical intervals", "Investigate repeated regeneration or add a retention policy", safe, regenerationCount));
        else if (safe && result.bytes >= 1ULL * GB)
            recommendations.push_back(makeRecommendation(result, 100, "inactive cache without warnings above 1 GB", "Safe cleanup candidate", true));
        else if (result.growthBytes >= static_cast<int64_t>(512ULL * MB))
            recommendations.push_back(makeRecommendation(result, 95, "cache grew by " + formatSignedBytes(result.growthBytes) + " since the previous scan", "Inspect this cache before it grows further", safe));
        else if (currentAgeDays >= 90 && result.bytes >= 250ULL * MB)
            recommendations.push_back(makeRecommendation(result, 85, "cache is old and still consuming meaningful disk space", "Review for cleanup", safe));
        else if (result.hasWarnings())
            recommendations.push_back(makeRecommendation(result, 70, "tool warnings suggest the cache may still be active", "Use safe cleanup or wait for the tool to finish", false));
        else if (result.active && result.bytes >= 500ULL * MB)
            recommendations.push_back(makeRecommendation(result, 60, "large cache is associated with an active tool", "Defer cleanup until the tool is idle", false));
        else if (result.bytes >= 500ULL * MB)
            recommendations.push_back(makeRecommendation(result, 55, "cache is large enough to be worth a cleanup review", "Review cleanup options", safe));
        else if (currentAgeDays >= 30 && result.bytes >= 100ULL * MB)
            recommendations.push_back(makeRecommendation(result, 50, "cache is old enough to justify a review", "Consider clearing it if the tool is no longer needed", safe));
    }

    std::stable_sort(insights.largestCaches.begin(), insights.largestCaches.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.second != rhs.second) return lhs.second > rhs.second;
        return lhs.first < rhs.first;
    });

    std::stable_sort(insights.cacheGrowth.begin(), insights.cacheGrowth.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.second != rhs.second) return lhs.second > rhs.second;
        return lhs.first < rhs.first;
    });

    std::stable_sort(insights.categoryBytes.begin(), insights.categoryBytes.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.second != rhs.second) return lhs.second > rhs.second;
        return lhs.first < rhs.first;
    });

    std::stable_sort(recommendations.begin(), recommendations.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.priority != rhs.priority) return lhs.priority > rhs.priority;
        if (lhs.bytes != rhs.bytes) return lhs.bytes > rhs.bytes;
        if (lhs.growthBytes != rhs.growthBytes) return lhs.growthBytes > rhs.growthBytes;
        return lhs.name < rhs.name;
    });

    for (auto& recommendation : recommendations) {
        const auto result = std::find_if(results.begin(), results.end(), [&](const auto& item) { return item.name == recommendation.name; });
        if (result != results.end()) {
            const auto evaluation = policy.evaluate(*result);
            recommendation.policySelected = evaluation.selected;
            recommendation.policyRule = evaluation.matchedRule;
            recommendation.policyExclusion = evaluation.exclusionReason;
            recommendation.safetyChecks = evaluation.safetyChecks;
        }
    }

    insights.recommendations = std::move(recommendations);

    if (!history.empty())
    {
        const std::size_t limit = std::min<std::size_t>(history.size(), 6);
        insights.history.reserve(limit);
        int64_t totalDelta = 0;
        std::size_t deltaCount = 0;

        for (std::size_t i = 0; i < limit; ++i)
        {
            const auto& snapshot = history[i];
            const int64_t delta = (i + 1 < limit)
                ? static_cast<int64_t>(snapshot.totalBytes) - static_cast<int64_t>(history[i + 1].totalBytes)
                : 0;
            CacheTrendPoint point;
            point.label = snapshot.getTimestampString();
            point.totalBytes = snapshot.totalBytes;
            point.deltaBytes = delta;
            insights.history.push_back(std::move(point));
            if (i + 1 < limit)
            {
                totalDelta += delta;
                ++deltaCount;
            }
        }

        insights.latestGrowthBytes = insights.history.empty() ? 0 : insights.history.front().deltaBytes;
        insights.averageGrowthBytes = deltaCount == 0 ? 0 : totalDelta / static_cast<int64_t>(deltaCount);
        if (history.size() >= 2 && history[1].totalBytes > 0)
        {
            const int64_t latest = static_cast<int64_t>(history[0].totalBytes);
            const int64_t previous = static_cast<int64_t>(history[1].totalBytes);
            insights.latestGrowthPercent = static_cast<double>(latest - previous) * 100.0 / static_cast<double>(previous);
        }

    insights.dailyGrowth = buildGrowthSummaries(history, "daily");
    insights.weeklyGrowth = buildGrowthSummaries(history, "weekly");
    insights.monthlyGrowth = buildGrowthSummaries(history, "monthly");

    if (history.size() >= 2)
    {
        std::map<std::string, int64_t> currentCategories;
        std::map<std::string, int64_t> previousCategories;
        for (const auto& result : history[0].results)
            if (result.found) currentCategories[result.category.empty() ? "misc" : result.category] += static_cast<int64_t>(result.bytes);
        for (const auto& result : history[1].results)
            if (result.found) previousCategories[result.category.empty() ? "misc" : result.category] += static_cast<int64_t>(result.bytes);
        for (const auto& [category, bytes] : currentCategories)
            insights.categoryGrowth.emplace_back(category, bytes - previousCategories[category]);
        std::stable_sort(insights.categoryGrowth.begin(), insights.categoryGrowth.end(), [](const auto& lhs, const auto& rhs) {
            if (lhs.second != rhs.second) return lhs.second > rhs.second;
            return lhs.first < rhs.first;
        });
    }

    if (!history.empty())
    {
        for (const auto& result : results)
        {
            if (!result.isUsable()) continue;
            std::vector<uint64_t> previousBytes;
            for (std::size_t index = 1; index < history.size(); ++index)
            {
                const auto prior = std::find_if(history[index].results.begin(), history[index].results.end(), [&](const auto& item) { return item.name == result.name; });
                if (prior != history[index].results.end() && prior->found) previousBytes.push_back(prior->bytes);
            }
            const uint64_t baseline = meanBytes(previousBytes);
            const int64_t delta = previousBytes.empty() ? 0 : static_cast<int64_t>(result.bytes) - static_cast<int64_t>(baseline);
            if (baseline > 0 && result.bytes >= baseline * 2 && result.bytes >= 250ULL * MB)
                addAnomaly(insights, result, history, "cache is at least twice its measured historical baseline", baseline, delta, "high", 0.92, "Inspect recent builds and retention settings");
            else if (result.growthBytes >= static_cast<int64_t>(512ULL * MB))
                addAnomaly(insights, result, history, "single-scan growth exceeded 512 MiB", baseline, result.growthBytes, "medium", 0.85, "Review the generating tool before cleanup");
            else if (positiveGrowthCount(result.name, history) >= 3)
                addAnomaly(insights, result, history, "repeated positive growth was measured across scans", baseline, delta, "medium", 0.78, "Investigate repeated regeneration");
            else if (ageDays(result) >= 180 && result.bytes >= 250ULL * MB)
                addAnomaly(insights, result, history, "large artifact has not been modified recently", baseline, delta, "low", 0.70, "Confirm the project is still active before removal");
        }
    }

    if (history.size() >= 2)
    {
        const auto newest = history.front().timestamp;
        const auto oldest = history.back().timestamp;
        const double days = std::chrono::duration<double, std::ratio<86400>>(newest - oldest).count();
        const int64_t delta = static_cast<int64_t>(history.front().totalBytes) - static_cast<int64_t>(history.back().totalBytes);
        if (days >= 1.0 && delta > 0)
        {
            insights.forecast.available = true;
            insights.forecast.dailyGrowthBytes = static_cast<double>(delta) / days;
            insights.forecast.confidence = history.size() >= 5 ? 0.75 : 0.55;
            insights.forecast.thresholdBytes = std::max<uint64_t>(1ULL * GB, insights.totalBytes * 2);
            insights.forecast.estimatedDaysToThreshold = static_cast<double>(insights.forecast.thresholdBytes - std::min(insights.totalBytes, insights.forecast.thresholdBytes)) / insights.forecast.dailyGrowthBytes;
            insights.forecast.basis = "measured historical total-byte slope";
            insights.forecast.warning = "estimate only; it assumes the observed rate remains stable";
        }
        else
        {
            insights.forecast.warning = "insufficient measured positive growth over at least one day";
            insights.forecast.basis = "no reliable daily interval";
        }
    }
    else
    {
        insights.forecast.warning = "at least two historical scans are required";
        insights.forecast.basis = "insufficient history";
    }
    }

    const int64_t warningPenalty = std::min<int64_t>(20, static_cast<int64_t>(insights.warningCount) * 4);
    const int64_t activePenalty = std::min<int64_t>(10, static_cast<int64_t>(insights.activeCount) * 2);
    const int64_t totalPenalty = penaltyForTotalBytes(insights.totalBytes);
    const int64_t growthPenalty = penaltyForGrowth(insights.latestGrowthBytes);
    int64_t agePenalty = 0;
    for (const auto& result : results)
        if (result.isUsable()) agePenalty += penaltyForAge(ageDays(result));
    agePenalty = std::min<int64_t>(15, agePenalty);

    int64_t score = 100 - warningPenalty - activePenalty - totalPenalty - growthPenalty - agePenalty;
    if (insights.foundCount == 0) score = 100;
    else if (insights.latestGrowthBytes < 0) score = std::min<int64_t>(100, score + 4);
    score = std::clamp<int64_t>(score, 0, 100);
    insights.health.score = static_cast<int>(score);
    insights.health.label = cacheHealthLabel(insights.health.score);

    if (insights.foundCount == 0)
        insights.health.factors.push_back("no cache directories were found");
    else
    {
        if (totalPenalty > 0) insights.health.factors.push_back("disk usage pressure: -" + std::to_string(totalPenalty));
        if (growthPenalty > 0) insights.health.factors.push_back("growth pressure: -" + std::to_string(growthPenalty));
        if (warningPenalty > 0) insights.health.factors.push_back("warnings: -" + std::to_string(warningPenalty));
        if (activePenalty > 0) insights.health.factors.push_back("active caches: -" + std::to_string(activePenalty));
        if (agePenalty > 0) insights.health.factors.push_back("age pressure: -" + std::to_string(agePenalty));
        if (insights.latestGrowthBytes < 0) insights.health.factors.push_back("recent growth is negative, which improves the score");
    }

    return insights;
}
