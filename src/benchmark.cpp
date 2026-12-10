#include "cleaner/CleanEngine.hpp"
#include "core/Config.hpp"
#include "scanner/ScannerEngine.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <thread>

#ifdef __linux__
#include <unistd.h>
#endif

namespace {

std::size_t bestEffortResidentSetBytes()
{
#ifdef __linux__
    std::ifstream statm("/proc/self/statm");
    long pages = 0;
    long resident = 0;
    if (statm >> pages >> resident)
    {
        const long pageSize = static_cast<long>(::sysconf(_SC_PAGESIZE));
        if (pageSize > 0)
            return static_cast<std::size_t>(resident) * static_cast<std::size_t>(pageSize);
    }
#endif
    return 0;
}

} // namespace

int main()
{
    AppConfig config = ConfigLoader::load();
    ScannerEngine scanner;

    const auto scanStart = std::chrono::steady_clock::now();
    const auto results = scanner.scan({}, config, ScanOptions{ScanMode::full, 0});
    const auto scanEnd = std::chrono::steady_clock::now();
    const auto fullMetrics = scanner.lastMetrics();
    const auto warmStart = std::chrono::steady_clock::now();
    const auto warmResults = scanner.scan({}, config, ScanOptions{ScanMode::incremental, 0});
    const auto warmEnd = std::chrono::steady_clock::now();
    const auto incrementalMetrics = scanner.lastMetrics();

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "devclean-benchmark";
    std::error_code setupError;
    std::filesystem::remove_all(tempDir, setupError);
    std::filesystem::create_directories(tempDir / "nested");
    std::ofstream(tempDir / "nested" / "sample.txt") << "benchmark";

    struct Fixture
    {
        std::string name;
        std::filesystem::path path;
    };
    const std::vector<Fixture> fixtures{
        {"small", tempDir / "fixtures" / "small"},
        {"deep", tempDir / "fixtures" / "deep"},
        {"large-files", tempDir / "fixtures" / "large-files"}
    };
    std::vector<CacheDefinition> benchmarkCaches;
    for (const auto& fixture : fixtures)
    {
        std::filesystem::create_directories(fixture.path);
        CacheDefinition cache;
        cache.name = "benchmark-" + fixture.name;
        cache.category = "benchmark";
        cache.enabled = true;
        cache.linuxPath = fixture.path;
        cache.windowsPath = fixture.path;
        cache.cachePaths = {fixture.path};
        benchmarkCaches.push_back(cache);
    }
    for (int index = 0; index < 8; ++index)
        std::ofstream(fixtures[0].path / ("file-" + std::to_string(index) + ".txt")) << "small fixture";
    auto deepPath = fixtures[1].path;
    for (int depth = 0; depth < 16; ++depth)
    {
        deepPath /= "level-" + std::to_string(depth);
        std::filesystem::create_directories(deepPath);
        std::ofstream(deepPath / "deep.txt") << "deep fixture";
    }
    std::filesystem::create_directories(fixtures[2].path / "partition");
    for (int index = 0; index < 512; ++index)
        std::ofstream(fixtures[2].path / "partition" / ("file-" + std::to_string(index) + ".bin")) << "large fixture";

    AppConfig benchmarkConfig;
    benchmarkConfig.customCaches = benchmarkCaches;
    for (const auto& fixture : fixtures)
    {
        const std::string cacheName = "benchmark-" + fixture.name;
        const std::vector<std::string> filter{cacheName};
        const auto coldStart = std::chrono::steady_clock::now();
        const auto cold = scanner.scan(filter, benchmarkConfig, ScanOptions{ScanMode::incremental, 1});
        const auto coldEnd = std::chrono::steady_clock::now();
        const auto coldMetrics = scanner.lastMetrics();
        const auto fixtureWarmStart = std::chrono::steady_clock::now();
        const auto warm = scanner.scan(filter, benchmarkConfig, ScanOptions{ScanMode::incremental, 4});
        const auto fixtureWarmEnd = std::chrono::steady_clock::now();
        const auto warmMetrics = scanner.lastMetrics();
        const auto full = scanner.scan(filter, benchmarkConfig, ScanOptions{ScanMode::full, 4});
        const bool accurate = !cold.empty() && !warm.empty() && !full.empty() &&
            cold.front().bytes == full.front().bytes && warm.front().bytes == full.front().bytes &&
            cold.front().files == full.front().files && warm.front().files == full.front().files;
        std::cout << "fixture_" << fixture.name << "_cold_ms="
                  << std::chrono::duration_cast<std::chrono::milliseconds>(coldEnd - coldStart).count() << '\n';
        std::cout << "fixture_" << fixture.name << "_warm_ms="
                  << std::chrono::duration_cast<std::chrono::milliseconds>(fixtureWarmEnd - fixtureWarmStart).count() << '\n';
        std::cout << "fixture_" << fixture.name << "_cold_files=" << coldMetrics.filesVisited << '\n';
        std::cout << "fixture_" << fixture.name << "_warm_files=" << warmMetrics.filesVisited << '\n';
        std::cout << "fixture_" << fixture.name << "_warm_cache_hits=" << warmMetrics.metadataHits << '\n';
        std::cout << "fixture_" << fixture.name << "_warm_bytes_inspected=" << warmMetrics.bytesInspected << '\n';
        std::cout << "fixture_" << fixture.name << "_accurate=" << (accurate ? 1 : 0) << '\n';
    }

    CleanEngine cleaner;
    const auto deleteStart = std::chrono::steady_clock::now();
    const auto cleanResult = cleaner.removeDirectory(tempDir);
    const auto deleteEnd = std::chrono::steady_clock::now();

    const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(scanEnd - scanStart).count();
    const auto deleteMs = std::chrono::duration_cast<std::chrono::milliseconds>(deleteEnd - deleteStart).count();
    const auto memoryBytes = bestEffortResidentSetBytes();

    std::cout << "devclean benchmark\n";
    std::cout << "scan_time_ms=" << scanMs << '\n';
    std::cout << "scan_results=" << results.size() << '\n';
    std::cout << "full_files_visited=" << fullMetrics.filesVisited << '\n';
    std::cout << "full_directories_visited=" << fullMetrics.directoriesVisited << '\n';
    std::cout << "full_bytes_inspected=" << fullMetrics.bytesInspected << '\n';
    std::cout << "incremental_time_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(warmEnd - warmStart).count() << '\n';
    std::cout << "incremental_results=" << warmResults.size() << '\n';
    std::cout << "incremental_metadata_hits=" << incrementalMetrics.metadataHits << '\n';
    std::cout << "incremental_metadata_misses=" << incrementalMetrics.metadataMisses << '\n';
    std::cout << "incremental_files_visited=" << incrementalMetrics.filesVisited << '\n';
    std::cout << "incremental_bytes_inspected=" << incrementalMetrics.bytesInspected << '\n';
    std::cout << "delete_time_ms=" << deleteMs << '\n';
    std::cout << "delete_success=" << (cleanResult.success ? 1 : 0) << '\n';
    std::cout << "memory_bytes=" << memoryBytes << '\n';
    std::cout << "hardware_threads=" << std::thread::hardware_concurrency() << '\n';

    return cleanResult.success ? 0 : 1;
}
