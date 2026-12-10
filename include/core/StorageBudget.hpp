#pragma once

#include <cstdint>
#include "core/ScanHistory.hpp"
#include <string>
#include <vector>

struct StorageBudget
{
    uint64_t limitBytes = 0;
    uint64_t currentBytes = 0;
    uint64_t reclaimableBytes = 0;
    uint64_t projectedBytes = 0;
    uint64_t headroomBytes = 0;
    uint64_t requiredReclaimBytes = 0;
    bool exceeded = false;
    bool canMeetLimit = true;
    double utilization = 0.0;
    double projectedUtilization = 0.0;
    double measuredDailyGrowthBytes = 0.0;
    double forecastConfidence = 0.0;
    double estimatedDaysToLimit = 0.0;
    bool forecastAvailable = false;
    std::string forecastWarning;
};

struct StorageBudgetItem
{
    std::string name;
    uint64_t bytes = 0;
    uint64_t reclaimableBytes = 0;
    bool safe = false;
};

StorageBudget calculateStorageBudget(uint64_t limitBytes,
                                     uint64_t currentBytes,
                                     uint64_t reclaimableBytes);

StorageBudget calculateStorageBudget(uint64_t limitBytes,
                                     uint64_t currentBytes,
                                     uint64_t reclaimableBytes,
                                     const std::vector<ScanSnapshot>& history);

// Estimates pressure from measured history; it never mutates the filesystem.
StorageBudget estimateStorageTrend(StorageBudget budget,
                                   const std::vector<ScanSnapshot>& history);

std::vector<StorageBudgetItem> rankBudgetCandidates(std::vector<StorageBudgetItem> items);

double budgetUsageRatio(const StorageBudget& budget);
double budgetProjectedUsageRatio(const StorageBudget& budget);
uint64_t budgetRequiredReclaim(const StorageBudget& budget);
double budgetReclaimCoverage(const StorageBudget& budget);
double budgetHeadroomRatio(const StorageBudget& budget);
uint64_t budgetSavingsBytes(const StorageBudget& budget);
double budgetSavingsRatio(const StorageBudget& budget);
bool budgetWithinLimit(const StorageBudget& budget);
bool budgetNeedsReclaim(const StorageBudget& budget);
bool budgetHasShortfall(const StorageBudget& budget);
bool budgetCanMeetLimit(const StorageBudget& budget);
bool budgetHasHeadroom(const StorageBudget& budget);
bool budgetHasReclaimableData(const StorageBudget& budget);
bool budgetFullyReclaimable(const StorageBudget& budget);

inline bool budgetIsUnlimited(const StorageBudget& budget)
{
    return budget.limitBytes == 0;
}
