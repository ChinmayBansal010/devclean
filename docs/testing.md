# Testing Guide

## Configure

The project uses CMake and CTest. A vcpkg checkout is included for reproducible dependency setup.

```bash
./vcpkg/bootstrap-vcpkg.sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/vcpkg/scripts/buildsystems/vcpkg.cmake
```

On Windows, use `vcpkg/bootstrap-vcpkg.bat` and a CMake generator supported by the installed compiler.

## Build and test

```bash
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The CLI test executable covers argument parsing, cache registry matching, configuration migration, environment-driven cache paths, plugin loading, protected-path checks, and destructive-cleanup behavior.

Phase 1 adds isolated temporary-tree coverage for protected roots, nested symlink
traversal, Unicode paths, quarantine/restore, restore conflicts, missing quarantine
data, and corrupted manifests. Cleanup tests use temporary directories and redirect
the DevClean data directory through `HOME`/`APPDATA`; they never target real user
cache directories.

Phase 2 adds isolated scanner coverage for persisted metadata reuse, malformed metadata
fallback, added/modified/deleted/renamed entries, missing roots, deterministic output
across bounded worker counts, and Unicode temporary paths. The benchmark target creates
small, deep, and large-file-count fixtures and reports observed cold/warm timings,
metadata hits, inspected bytes, resident memory, and full-scan accuracy comparisons.

Phase 3 adds temporary-tree duplicate tests for streaming full hashes, size-only
candidates, hard-link exclusion, and read-only behavior. Intelligence tests cover
reproducible daily/weekly/monthly summaries, measured anomalies, regeneration counts,
forecast confidence, and insufficient-history behavior.

Phase 4 adds deterministic policy tests for profile matching, exclusions, retention,
safe-mode decisions, cleanup budgets and explanation metadata. Profile commands are
configuration-only and are tested separately from cleanup execution.

Phase 6 adds parser coverage for CI subcommands, report format aliases, explicit
cleanup authorization, watch intervals, threshold sizes, and one-shot monitoring.
CI and watch integration uses JSON output and isolated configuration where needed;
no tests install schedules or clean user directories.

## Sanitizers

Enable AddressSanitizer and UndefinedBehaviorSanitizer on supported toolchains:

```bash
cmake -S . -B build-sanitize -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DENABLE_SANITIZERS=ON \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build-sanitize --parallel
ctest --test-dir build-sanitize --output-on-failure
```

## Static analysis

When the tools are installed, the repository exposes CMake targets for clang-tidy, cppcheck, and formatting:

```bash
cmake --build build --target tidy
cmake --build build --target cppcheck
cmake --build build --target format
```

CI runs the test suite on Linux, macOS, and Windows and also runs sanitizer and static-analysis jobs.
