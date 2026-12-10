#include "scanner/ScanMetadata.hpp"
#include "scanner/ScannerEngine.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

int main()
{
    const auto root = fs::temp_directory_path() / "devclean-phase2-incremental-unicode-\xE2\x98\x83";
    fs::remove_all(root);
    fs::create_directories(root / "cache" / "nested");
    std::ofstream(root / "cache" / "stable.txt") << "stable";
    std::ofstream(root / "cache" / "modified.txt") << "before";
    std::ofstream(root / "cache" / "renamed.txt") << "rename me";
    std::ofstream(root / "cache" / "deleted.txt") << "delete me";

    AppConfig config;
    CacheDefinition cache;
    cache.name = "phase2-test-cache";
    cache.category = "test";
    cache.enabled = true;
    cache.linuxPath = root / "cache";
    cache.windowsPath = root / "cache";
    cache.cachePaths = {root / "cache"};
    config.customCaches.push_back(cache);

    ScanMetadataStore::clear();
    ScannerEngine scanner;
    const ScanOptions incremental{ScanMode::incremental, 2};

    const auto first = scanner.scan({"phase2-test-cache"}, config, incremental);
    assert(first.size() == 1);
    assert(first.front().found);
    assert(scanner.lastMetrics().metadataMisses == 1);
    assert(scanner.lastMetrics().metadataHits == 0);

    const auto second = scanner.scan({"phase2-test-cache"}, config, incremental);
    assert(second.size() == 1);
    assert(second.front().bytes == first.front().bytes);
    assert(scanner.lastMetrics().metadataHits == 1);
    assert(scanner.lastMetrics().bytesInspected == 0);

    {
        std::ofstream corrupt(ScanMetadataStore::directory() / "phase2-test-cache.json", std::ios::trunc);
        corrupt << "{not valid json";
    }
    const auto recoveredFromCorruption = scanner.scan({"phase2-test-cache"}, config, incremental);
    assert(recoveredFromCorruption.size() == 1);
    assert(scanner.lastMetrics().metadataMisses == 1);

    std::ofstream(root / "cache" / "modified.txt", std::ios::app) << " changed";
    fs::rename(root / "cache" / "renamed.txt", root / "cache" / "renamed-after-scan.txt");
    fs::remove(root / "cache" / "deleted.txt");
    std::ofstream(root / "cache" / "added.txt") << "new";

    const auto changed = scanner.scan({"phase2-test-cache"}, config, incremental);
    assert(changed.size() == 1);
    assert(changed.front().found);
    assert(scanner.lastMetrics().metadataHits == 0);
    assert(scanner.lastMetrics().modifiedEntries >= 1);
    assert(scanner.lastMetrics().addedEntries >= 1);
    assert(scanner.lastMetrics().deletedEntries >= 1);
    assert(scanner.lastMetrics().renamedEntries >= 1);

    const auto noCache = scanner.scan({"phase2-test-cache"}, config, ScanOptions{ScanMode::noCache, 1});
    assert(noCache.size() == 1);
    assert(scanner.lastMetrics().metadataHits == 0);

    const auto missingRoot = root / "missing-cache";
    cache.name = "phase2-missing-cache";
    cache.linuxPath = missingRoot;
    cache.windowsPath = missingRoot;
    cache.cachePaths = {missingRoot};
    config.customCaches = {cache};
    const auto missing = scanner.scan({"phase2-missing-cache"}, config, incremental);
    assert(missing.size() == 1);
    assert(!missing.front().found);

    fs::remove_all(root);
    ScanMetadataStore::clear();
    return 0;
}
