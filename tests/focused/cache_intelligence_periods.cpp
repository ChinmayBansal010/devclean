#include "core/CacheInsights.hpp"

#include <cassert>
#include <chrono>

int main()
{
    using namespace std::chrono_literals;
    const auto now = std::chrono::system_clock::now();
    std::vector<ScanSnapshot> history;
    for (int index = 0; index < 4; ++index)
    {
        ScanSnapshot snapshot;
        snapshot.timestamp = now - std::chrono::hours(24 * index);
        snapshot.totalBytes = static_cast<uint64_t>(400 - index * 100) * 1024ULL * 1024ULL;
        ScanResult result;
        result.name = "rebuilding";
        result.category = "cpp";
        result.found = true;
        result.enabled = true;
        result.bytes = snapshot.totalBytes;
        result.files = 4;
        snapshot.results.push_back(result);
        history.push_back(std::move(snapshot));
    }

    auto current = history.front().results;
    current.front().growthBytes = 100ULL * 1024ULL * 1024ULL;
    const auto insights = buildCacheInsights(current, history);
    assert(!insights.dailyGrowth.empty());
    assert(!insights.weeklyGrowth.empty());
    assert(!insights.monthlyGrowth.empty());
    assert(insights.forecast.available);
    assert(!insights.anomalies.empty());
    assert(!insights.recommendations.empty());
    assert(insights.recommendations.front().regenerationCount >= 3);
    assert(insights.categoryBytes.front().first == "cpp");
    assert(!insights.categoryGrowth.empty());
    assert(insights.categoryGrowth.front().second > 0);
    return 0;
}
