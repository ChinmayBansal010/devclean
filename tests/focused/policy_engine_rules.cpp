#include "core/CleanupPlanner.hpp"
#include "core/DeveloperProfiles.hpp"
#include "core/PolicyEngine.hpp"

#include <cassert>
#include <chrono>

int main()
{
    AppConfig config;
    config.activeProfile = "cpp";
    config.policy.categoryRetentionSeconds["build"] = 10;
    config.policy.global.excludes = {"excluded"};

    ScanResult selected;
    selected.name = "cpp-build";
    selected.category = "build";
    selected.location = std::filesystem::temp_directory_path() / "devclean-policy-cpp";
    selected.bytes = 128;
    selected.files = 2;
    selected.found = true;
    selected.age = std::chrono::hours(24 * 31);

    ScanResult excluded = selected;
    excluded.name = "excluded";
    PolicyEngine engine(config);
    const auto first = engine.evaluate(selected, true);
    const auto second = engine.evaluate(selected, true);
    assert(first.selected && first.executionEligible);
    assert(first.matchedRule == second.matchedRule);
    assert(!engine.evaluate(excluded, true).selected);

    const auto plan = buildCleanupPlan({selected, excluded}, 0, true, config);
    assert(plan.items.size() == 1);
    assert(plan.items.front().matchedPolicyRule == "profile: cpp");
    assert(!plan.items.front().safetyChecks.empty());

    assert(findDeveloperProfile("PYTHON") != nullptr);
    return 0;
}
