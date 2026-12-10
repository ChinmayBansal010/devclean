#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

enum class CleanupOperationStatus
{
    planned,
    inProgress,
    completed,
    partiallyCompleted,
    failed,
    recovered
};

struct CleanupManifestEntry
{
    std::string cache;
    std::string originalPath;
    std::string quarantinePath;
    uint64_t bytes = 0;
    uint64_t files = 0;
    std::string modified;
    std::string reason;
    std::string safetyPolicy;
    std::vector<std::string> warnings;
    bool executionEligible = false;
    bool confirmationRequired = true;
    bool completed = false;
    bool recoverable = false;
    std::string status;
    std::string error;
};

struct CleanupManifest
{
    std::string createdAt;
    std::string operationId;
    CleanupOperationStatus status = CleanupOperationStatus::planned;
    bool recoverable = false;
    std::string error;
    std::vector<CleanupManifestEntry> entries;
};

std::string createCleanupOperationId();
std::string cleanupTimestamp();
std::string serializeCleanupManifest(const CleanupManifest& manifest);
std::filesystem::path cleanupDataDirectory();
std::filesystem::path cleanupManifestPath(const std::string& operationId);
bool saveCleanupManifest(const CleanupManifest& manifest, std::string* error = nullptr);
bool loadCleanupManifest(const std::string& operationId,
                         CleanupManifest& manifest,
                         std::string* error = nullptr);
std::vector<CleanupManifest> listCleanupManifests(std::string* error = nullptr);
bool restoreCleanupManifest(CleanupManifest& manifest,
                            bool force,
                            std::string* error = nullptr);
std::string cleanupOperationStatusName(CleanupOperationStatus status);
