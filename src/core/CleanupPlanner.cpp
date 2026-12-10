#include "core/CleanupPlanner.hpp"

#include "core/CleanupPolicy.hpp"
#include "core/PolicyEngine.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace {

std::size_t bestCandidate(const std::vector<CleanupPlanItem>& candidates,
                          const std::vector<bool>& selected,
                          uint64_t remaining)
{
    std::size_t best = candidates.size();
    uint64_t bestBytes = 0;

    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        if (selected[i])
            continue;
        const uint64_t bytes = candidates[i].bytes;
        if (bytes <= remaining && bytes >= bestBytes)
        {
            best = i;
            bestBytes = bytes;
        }
    }

    if (best != candidates.size())
        return best;

    uint64_t smallestOvershoot = std::numeric_limits<uint64_t>::max();
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        if (selected[i] || candidates[i].bytes < remaining)
            continue;
        if (candidates[i].bytes < smallestOvershoot)
        {
            smallestOvershoot = candidates[i].bytes;
            best = i;
        }
    }

    return best;
}

void accountPlanItem(CleanupPlan& plan, const CleanupPlanItem& item)
{
    if (item.bytes > std::numeric_limits<uint64_t>::max() - plan.plannedBytes)
        plan.plannedBytes = std::numeric_limits<uint64_t>::max();
    else
        plan.plannedBytes += item.bytes;
    if (item.safe)
        if (item.bytes > std::numeric_limits<uint64_t>::max() - plan.safeBytes)
            plan.safeBytes = std::numeric_limits<uint64_t>::max();
        else
            plan.safeBytes += item.bytes;
    else
        if (item.bytes > std::numeric_limits<uint64_t>::max() - plan.unsafeBytes)
            plan.unsafeBytes = std::numeric_limits<uint64_t>::max();
        else
            plan.unsafeBytes += item.bytes;
}

}

CleanupPlan buildCleanupPlan(const std::vector<ScanResult>& results,
                             uint64_t targetBytes,
                             bool safeOnly)
{
    CleanupPlan plan;
    plan.requestedBytes = targetBytes;

    std::vector<CleanupPlanItem> candidates;
    for (const auto& result : results)
    {
        if (!cleanupCandidateMatches(result, safeOnly))
            continue;

        const bool safe = isCleanupSafe(result);
        CleanupPlanItem item;
        item.name = result.name;
        item.targetId = result.name;
        item.originalPath = result.location;
        item.bytes = cleanupEffectiveBytes(result);
        item.files = result.files;
        item.safe = safe;
        item.priority = cleanupPriority(result, safe);
        item.reason = safe ? "inactive and unprotected" : "requires explicit review";
        item.safetyPolicy = safe ? "inactive, warning-free, non-protected" : "explicit review required";
        item.warnings = result.warnings;
        item.executionEligible = true;
        item.confirmationRequired = true;
        candidates.push_back(std::move(item));
    }

    plan.candidateCount = candidates.size();

    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.priority != rhs.priority)
            return lhs.priority > rhs.priority;
        if (lhs.bytes != rhs.bytes)
            return lhs.bytes > rhs.bytes;
        if (lhs.name != rhs.name)
            return lhs.name < rhs.name;
        return lhs.originalPath.generic_string() < rhs.originalPath.generic_string();
    });

    if (targetBytes == 0)
    {
        plan.items = std::move(candidates);
        for (const auto& item : plan.items)
            accountPlanItem(plan, item);
        plan.targetReached = true;
        return plan;
    }

    std::vector<bool> selected(candidates.size(), false);
    while (plan.plannedBytes < targetBytes)
    {
        const uint64_t remaining = targetBytes - plan.plannedBytes;
        const std::size_t index = bestCandidate(candidates, selected, remaining);
        if (index == candidates.size())
            break;

        selected[index] = true;
        plan.items.push_back(candidates[index]);
        accountPlanItem(plan, candidates[index]);
    }

    plan.targetReached = plan.plannedBytes >= targetBytes;
    return plan;
}

CleanupPlan buildCleanupPlan(const std::vector<ScanResult>& results,
                             uint64_t targetBytes,
                             bool safeOnly,
                             const AppConfig& config)
{
    CleanupPlan plan;
    plan.requestedBytes = targetBytes;
    PolicyEngine policy(config);
    plan.policyBudgetBytes = config.policy.global.maxCleanupBytes;
    plan.budgetLimited = plan.policyBudgetBytes > 0;
    std::vector<CleanupPlanItem> candidates;
    for (const auto& result : results) {
        const auto evaluation = policy.evaluate(result, safeOnly);
        if (!evaluation.selected) continue;
        CleanupPlanItem item;
        item.name = result.name;
        item.targetId = result.name;
        item.originalPath = result.location;
        item.bytes = cleanupEffectiveBytes(result);
        item.files = result.files;
        item.safe = evaluation.safetyPassed;
        item.priority = cleanupPriority(result, item.safe);
        item.reason = evaluation.explanations.empty() ? "selected by policy" : evaluation.explanations.front();
        item.safetyPolicy = evaluation.matchedRule + "; safety level=" + config.policy.global.safetyLevel;
        item.warnings = result.warnings;
        item.executionEligible = evaluation.executionEligible;
        item.confirmationRequired = evaluation.confirmationRequired;
        item.matchedPolicyRule = evaluation.matchedRule;
        item.safetyChecks = evaluation.safetyChecks;
        candidates.push_back(std::move(item));
    }
    plan.candidateCount = candidates.size();
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.priority != rhs.priority) return lhs.priority > rhs.priority;
        if (lhs.bytes != rhs.bytes) return lhs.bytes > rhs.bytes;
        if (lhs.name != rhs.name) return lhs.name < rhs.name;
        return lhs.originalPath.generic_string() < rhs.originalPath.generic_string();
    });
    const uint64_t selectionTarget = plan.policyBudgetBytes > 0
        ? (targetBytes == 0 ? plan.policyBudgetBytes : std::min(targetBytes, plan.policyBudgetBytes))
        : targetBytes;
    if (selectionTarget == 0) {
        plan.items = std::move(candidates);
        for (const auto& item : plan.items) accountPlanItem(plan, item);
        plan.targetReached = true;
        return plan;
    }
    std::vector<bool> selected(candidates.size(), false);
    while (plan.plannedBytes < selectionTarget) {
        const auto index = bestCandidate(candidates, selected, selectionTarget - plan.plannedBytes);
        if (index == candidates.size()) break;
        selected[index] = true;
        plan.items.push_back(candidates[index]);
        accountPlanItem(plan, candidates[index]);
    }
    plan.targetReached = targetBytes == 0 ? plan.plannedBytes > 0 : plan.plannedBytes >= targetBytes;
    return plan;
}
