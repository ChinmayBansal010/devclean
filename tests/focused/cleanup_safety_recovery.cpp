#include "cleaner/CleanEngine.hpp"
#include "engine/CleanupManifest.hpp"
#include "platform/Filesystem.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void setHome(const fs::path& home)
{
#ifdef _WIN32
    _putenv_s("APPDATA", (home / "AppData" / "Roaming").string().c_str());
    _putenv_s("USERPROFILE", home.string().c_str());
#else
    setenv("HOME", home.string().c_str(), 1);
#endif
}
}

int main()
{
    const auto root = fs::temp_directory_path() /
        ("devclean-phase1-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    setHome(root);

    const auto cache = root / "caches" / "unicode é";
    fs::create_directories(cache / "nested");
    std::ofstream(cache / "nested" / "artifact.txt") << "recover me";

    std::string error;
    assert(Filesystem::validateCleanupPath(cache, cache, &error));
    assert(Filesystem::isProtectedPath(root) == false);
    assert(!Filesystem::validateCleanupPath(fs::path("/"), fs::path("/"), &error));
    assert(!Filesystem::validateCleanupPath(root / "missing", root, &error));

#ifndef _WIN32
    const auto link = cache / "external-link";
    std::error_code linkError;
    fs::create_directory_symlink(root, link, linkError);
    if (!linkError)
        assert(!Filesystem::validateCleanupPath(cache, cache, &error));
    fs::remove(link, linkError);
#endif

    CleanupManifest manifest;
    manifest.operationId = createCleanupOperationId();
    manifest.status = CleanupOperationStatus::planned;
    CleanEngine cleaner;
    const auto result = cleaner.quarantineDirectory(cache, "unicode-cache", manifest);
    assert(result.success);
    assert(result.recoverable);
    assert(!fs::exists(cache));
    assert(!manifest.entries.empty());
    assert(saveCleanupManifest(manifest, &error));

    fs::create_directories(cache);
    std::ofstream(cache / "newer-user-data.txt") << "must not be overwritten";
    assert(!restoreCleanupManifest(manifest, false, &error));
    assert(fs::exists(cache / "newer-user-data.txt"));
    assert(restoreCleanupManifest(manifest, true, &error));
    assert(fs::exists(cache / "nested" / "artifact.txt"));
    assert(fs::exists(cleanupManifestPath(manifest.operationId)));

    CleanupManifest loaded;
    assert(loadCleanupManifest(manifest.operationId, loaded, &error));
    assert(loaded.status == CleanupOperationStatus::recovered);

    CleanupManifest missing;
    missing.operationId = createCleanupOperationId();
    CleanupManifestEntry missingEntry;
    missingEntry.cache = "missing";
    missingEntry.originalPath = (root / "missing-restore").string();
    missingEntry.quarantinePath = (cleanupDataDirectory() / "quarantine" / missing.operationId / "missing").string();
    missingEntry.recoverable = true;
    missing.entries.push_back(missingEntry);
    assert(!restoreCleanupManifest(missing, false, &error));
    assert(missing.status == CleanupOperationStatus::failed);

#ifndef _WIN32
    CleanupManifest partial;
    partial.operationId = createCleanupOperationId();
    const auto first = root / "partial-first";
    const auto second = root / "partial-second";
    fs::create_directories(first);
    std::ofstream(first / "file") << "first";
    fs::create_directories(second);
    std::error_code partialLinkError;
    fs::create_directory_symlink(root, second / "unsafe", partialLinkError);
    if (!partialLinkError)
    {
        assert(cleaner.quarantineDirectory(first, "first", partial).success);
        assert(!cleaner.quarantineDirectory(second, "second", partial).success);
        assert(std::any_of(partial.entries.begin(), partial.entries.end(), [](const auto& entry) {
            return entry.recoverable;
        }));
    }
#endif

    const auto corrupt = cleanupManifestPath("corrupt");
    fs::create_directories(corrupt.parent_path());
    std::ofstream(corrupt) << "not json";
    CleanupManifest ignored;
    assert(!loadCleanupManifest("corrupt", ignored, &error));

    fs::remove_all(root);
    return 0;
}
