#include "scanner/ScannerEngine.hpp"
#include "scanner/ScanMetadata.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main()
{
    const auto root = fs::temp_directory_path() / "devclean-phase2-parallel-determinism";
    fs::remove_all(root);
    fs::create_directories(root / "one");
    fs::create_directories(root / "two" / "nested");
    std::ofstream(root / "one" / "one.txt") << "one";
    std::ofstream(root / "two" / "nested" / "two.txt") << "two";

    AppConfig config;
    for (const auto& definition : {std::pair{"phase2-one", root / "one"}, std::pair{"phase2-two", root / "two"}})
    {
        CacheDefinition cache;
        cache.name = definition.first;
        cache.category = "test";
        cache.enabled = true;
        cache.linuxPath = definition.second;
        cache.windowsPath = definition.second;
        cache.cachePaths = {definition.second};
        config.customCaches.push_back(cache);
    }

    ScanMetadataStore::clear();
    ScannerEngine scanner;
    const std::vector<std::string> filters{"phase2-one", "phase2-two"};
    const auto oneWorker = scanner.scan(filters, config, ScanOptions{ScanMode::full, 1});
    const auto fourWorkers = scanner.scan(filters, config, ScanOptions{ScanMode::full, 4});
    assert(oneWorker.size() == 2);
    assert(fourWorkers.size() == oneWorker.size());
    for (std::size_t index = 0; index < oneWorker.size(); ++index)
    {
        assert(oneWorker[index].name == fourWorkers[index].name);
        assert(oneWorker[index].bytes == fourWorkers[index].bytes);
        assert(oneWorker[index].files == fourWorkers[index].files);
    }
    assert(scanner.lastMetrics().workerCount == 2);

    fs::remove_all(root);
    ScanMetadataStore::clear();
    return 0;
}
