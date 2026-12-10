#include "core/PolicyEngine.hpp"

#include "core/CleanupPolicy.hpp"
#include "core/DeveloperProfiles.hpp"
#include "platform/Filesystem.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool matchesAny(const ScanResult& result, const std::vector<std::string>& patterns)
{
    for (const auto& pattern : patterns)
    {
        if (policyPatternMatches(result.name, pattern) || policyPatternMatches(result.category, pattern)) return true;
        if (std::any_of(result.aliases.begin(), result.aliases.end(), [&](const auto& alias) { return policyPatternMatches(alias, pattern); })) return true;
    }
    return false;
}

PolicySettings mergedSettings(const PolicySettings& profile, const PolicySettings& global, const ToolPolicy* tool)
{
    PolicySettings result = profile;
    auto apply = [&](const PolicySettings& value) {
        if (!value.includes.empty()) result.includes = value.includes;
        if (!value.excludes.empty()) result.excludes.insert(result.excludes.end(), value.excludes.begin(), value.excludes.end());
        if (value.retentionSeconds > 0) result.retentionSeconds = value.retentionSeconds;
        if (value.minimumAgeSeconds > 0) result.minimumAgeSeconds = value.minimumAgeSeconds;
        if (value.maxCleanupBytes > 0) result.maxCleanupBytes = value.maxCleanupBytes;
        if (!value.safetyLevel.empty() && value.safetyLevel != "normal") result.safetyLevel = value.safetyLevel;
    };
    apply(global);
    if (tool != nullptr) apply(tool->settings);
    return result;
}
}

bool policyPatternMatches(const std::string& value, const std::string& pattern)
{
    const auto text = lower(value);
    const auto mask = lower(pattern);
    std::size_t textIndex = 0, maskIndex = 0, wildcard = std::string::npos, retry = 0;
    while (textIndex < text.size())
    {
        if (maskIndex < mask.size() && (mask[maskIndex] == '?' || mask[maskIndex] == text[textIndex])) { ++textIndex; ++maskIndex; }
        else if (maskIndex < mask.size() && mask[maskIndex] == '*') { wildcard = maskIndex++; retry = textIndex; }
        else if (wildcard != std::string::npos) { maskIndex = wildcard + 1; textIndex = ++retry; }
        else return false;
    }
    while (maskIndex < mask.size() && mask[maskIndex] == '*') ++maskIndex;
    return maskIndex == mask.size();
}

PolicyEngine::PolicyEngine(const AppConfig& config) : config_(config) {}

PolicyEvaluation PolicyEngine::evaluate(const ScanResult& result, bool safeOnly) const
{
    PolicyEvaluation evaluation;
    evaluation.safetyPassed = isCleanupSafe(result);
    evaluation.safetyChecks.push_back(result.active ? "active tool detected" : "no active tool detected");
    evaluation.safetyChecks.push_back(result.hasWarnings() ? "tool warnings present" : "no tool warnings");
    evaluation.safetyChecks.push_back(Filesystem::isProtectedPath(result.location) ? "protected path rejected" : "path is not protected");
    if (!result.isUsable() || result.bytes == 0)
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "cache is not usable or contains no measured bytes";
        return evaluation;
    }

    const auto profile = effectiveProfileSettings(config_);
    const auto toolIt = config_.policy.tools.find(lower(result.name));
    const auto settings = mergedSettings(profile, config_.policy.global, toolIt == config_.policy.tools.end() ? nullptr : &toolIt->second);
    evaluation.matchedRule = config_.activeProfile.empty() ? "global policy" : "profile: " + config_.activeProfile;
    if (!settings.includes.empty() && !matchesAny(result, settings.includes))
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "no include rule matched the cache name or category";
        evaluation.explanations.push_back(evaluation.exclusionReason);
        return evaluation;
    }
    if (matchesAny(result, settings.excludes) || matchesAny(result, config_.ignoredCaches))
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "an exclusion rule matched this cache";
        evaluation.explanations.push_back(evaluation.exclusionReason);
        return evaluation;
    }

    evaluation.requiredAgeSeconds = std::max(settings.retentionSeconds, settings.minimumAgeSeconds);
    const auto categoryIt = config_.policy.categoryRetentionSeconds.find(lower(result.category));
    if (categoryIt != config_.policy.categoryRetentionSeconds.end()) evaluation.requiredAgeSeconds = std::max(evaluation.requiredAgeSeconds, categoryIt->second);
    if (evaluation.requiredAgeSeconds > 0 && static_cast<uint64_t>(std::max<int64_t>(0, result.age.count())) < evaluation.requiredAgeSeconds)
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "retention/minimum-age requirement has not been met";
        evaluation.explanations.push_back(evaluation.exclusionReason);
        return evaluation;
    }
    evaluation.maxCleanupBytes = settings.maxCleanupBytes;
    if (evaluation.maxCleanupBytes > 0 && result.bytes > evaluation.maxCleanupBytes)
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "cache exceeds the configured per-item cleanup budget";
        evaluation.explanations.push_back(evaluation.exclusionReason);
        return evaluation;
    }

    const std::string level = lower(settings.safetyLevel);
    const bool requiresSafe = safeOnly || level == "safe";
    if (requiresSafe && !evaluation.safetyPassed)
    {
        evaluation.excluded = true;
        evaluation.exclusionReason = "safe policy requires an inactive, warning-free, unprotected cache";
        evaluation.explanations.push_back(evaluation.exclusionReason);
        return evaluation;
    }
    evaluation.selected = true;
    evaluation.executionEligible = !Filesystem::isProtectedPath(result.location);
    evaluation.confirmationRequired = !evaluation.safetyPassed || level != "safe";
    evaluation.explanations.push_back("matched " + evaluation.matchedRule);
    evaluation.explanations.push_back("retention and age requirements satisfied");
    evaluation.explanations.push_back(evaluation.safetyPassed ? "all baseline safety checks passed" : "selected for explicit review; baseline safety checks did not all pass");
    return evaluation;
}
