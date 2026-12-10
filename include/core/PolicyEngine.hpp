#pragma once

#include "core/Config.hpp"
#include "scanner/ScanResult.hpp"

#include <cstdint>
#include <string>
#include <vector>

struct PolicyEvaluation
{
    bool selected = false;
    bool excluded = false;
    bool safetyPassed = false;
    bool executionEligible = false;
    bool confirmationRequired = true;
    uint64_t requiredAgeSeconds = 0;
    uint64_t maxCleanupBytes = 0;
    std::string matchedRule;
    std::string exclusionReason;
    std::vector<std::string> explanations;
    std::vector<std::string> safetyChecks;
};

class PolicyEngine
{
public:
    explicit PolicyEngine(const AppConfig& config);

    PolicyEvaluation evaluate(const ScanResult& result, bool safeOnly = false) const;

private:
    AppConfig config_;
};

bool policyPatternMatches(const std::string& value, const std::string& pattern);
