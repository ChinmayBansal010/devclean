#pragma once

#include "core/Config.hpp"

#include <string>
#include <vector>

struct DeveloperProfile
{
    std::string name;
    std::string description;
    PolicySettings settings;
};

const std::vector<DeveloperProfile>& builtInDeveloperProfiles();
const DeveloperProfile* findDeveloperProfile(const std::string& name);
PolicySettings effectiveProfileSettings(const AppConfig& config);
