#include "core/ArgumentParser.hpp"

#include <cassert>

int main()
{
    char a0[] = "devclean"; char a1[] = "ci"; char a2[] = "scan"; char a3[] = "--threads"; char a4[] = "2";
    char* scanArgv[] = {a0, a1, a2, a3, a4};
    const auto scan = ArgumentParser::parse(5, scanArgv);
    assert(scan.command == "ci" && scan.targets.size() == 1 && scan.targets[0] == "scan" && scan.scanThreads == 2);

    char b0[] = "devclean"; char b1[] = "ci"; char b2[] = "clean"; char b3[] = "--dry-run";
    char* cleanArgv[] = {b0, b1, b2, b3};
    const auto clean = ArgumentParser::parse(4, cleanArgv);
    assert(clean.command == "ci" && clean.targets[0] == "clean" && clean.dryRun && !clean.authorizeCleanup);

    char c0[] = "devclean"; char c1[] = "ci"; char c2[] = "report"; char c3[] = "--format"; char c4[] = "json";
    char* reportArgv[] = {c0, c1, c2, c3, c4};
    const auto report = ArgumentParser::parse(5, reportArgv);
    assert(report.reportFormat == "json");

    char d0[] = "devclean"; char d1[] = "watch"; char d2[] = "--interval"; char d3[] = "5m"; char d4[] = "--threshold"; char d5[] = "2GB"; char d6[] = "--once";
    char* watchArgv[] = {d0, d1, d2, d3, d4, d5, d6};
    const auto watch = ArgumentParser::parse(7, watchArgv);
    assert(watch.command == "watch" && watch.watchIntervalSeconds == 300 && watch.storageThresholdBytes == 2ULL * 1024 * 1024 * 1024 && watch.once);
    return 0;
}
