#include "core/StorageBudget.hpp"

#include <cassert>
#include <chrono>

int main()
{
    const auto now = std::chrono::system_clock::now();
    ScanSnapshot newest;
    newest.timestamp = now;
    newest.totalBytes = 200;
    ScanSnapshot oldest;
    oldest.timestamp = now - std::chrono::hours(24 * 2);
    oldest.totalBytes = 100;
    const auto budget = calculateStorageBudget(400, 200, 0, {newest, oldest});
    assert(budget.forecastAvailable);
    assert(budget.measuredDailyGrowthBytes > 0.0);
    assert(budget.estimatedDaysToLimit > 0.0);
    assert(budget.forecastConfidence > 0.0);
    return 0;
}
