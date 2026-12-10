#pragma once

#include "core/ScanHistory.hpp"
#include "core/Config.hpp"
#include "scanner/ScanResult.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct CacheHealthSummary
{
    int score = 100;
    std::string label;
    std::vector<std::string> factors;
};

struct CacheTrendPoint
{
    std::string label;
    uint64_t totalBytes = 0;
    int64_t deltaBytes = 0;
};

struct GrowthSummary
{
    std::string period;
    uint64_t measuredBytes = 0;
    int64_t measuredDeltaBytes = 0;
    double measuredGrowthPercent = 0.0;
    std::size_t samples = 0;
};

struct StorageAnomaly
{
    std::string name;
    std::string reason;
    uint64_t observedBytes = 0;
    int64_t deltaBytes = 0;
    uint64_t baselineBytes = 0;
    std::string severity;
    double confidence = 0.0;
    std::string recommendedAction;
    bool measured = true;
};

struct StorageForecast
{
    bool available = false;
    bool estimated = true;
    double dailyGrowthBytes = 0.0;
    double confidence = 0.0;
    uint64_t thresholdBytes = 0;
    double estimatedDaysToThreshold = 0.0;
    std::string basis;
    std::string warning;
};

struct CacheRecommendation
{
    std::string name;
    std::string reason;
    std::string action;
    uint64_t bytes = 0;
    int64_t growthBytes = 0;
    int priority = 0;
    bool safe = false;
    uint64_t reclaimableBytes = 0;
    std::size_t regenerationCount = 0;
    std::string safetyClassification;
    bool estimated = false;
    bool policySelected = true;
    std::string policyRule;
    std::string policyExclusion;
    std::vector<std::string> safetyChecks;
};

struct CacheInsights
{
    CacheHealthSummary health;
    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    uint64_t totalDirectories = 0;
    std::size_t foundCount = 0;
    std::size_t activeCount = 0;
    std::size_t warningCount = 0;
    int64_t latestGrowthBytes = 0;
    int64_t averageGrowthBytes = 0;
    double latestGrowthPercent = 0.0;
    std::vector<CacheTrendPoint> history;
    std::vector<std::pair<std::string, int64_t>> cacheGrowth;
    std::vector<CacheRecommendation> recommendations;
    std::vector<std::pair<std::string, uint64_t>> largestCaches;
    std::vector<GrowthSummary> dailyGrowth;
    std::vector<GrowthSummary> weeklyGrowth;
    std::vector<GrowthSummary> monthlyGrowth;
    std::vector<std::pair<std::string, uint64_t>> categoryBytes;
    std::vector<std::pair<std::string, int64_t>> categoryGrowth;
    std::vector<StorageAnomaly> anomalies;
    StorageForecast forecast;
};

CacheInsights buildCacheInsights(const std::vector<ScanResult>& results,
                                 const std::vector<ScanSnapshot>& history);

CacheInsights buildCacheInsights(const std::vector<ScanResult>& results,
                                 const std::vector<ScanSnapshot>& history,
                                 const AppConfig& config);

std::string cacheHealthLabel(int score);
