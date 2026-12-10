# Optional desktop dashboard

DevClean has an optional Qt 6 Widgets dashboard. The default CMake configuration
builds only the CLI, so Qt is not required for command-line users or servers.

```bash
cmake -S . -B build-gui -G Ninja \
  -DDEVCLEAN_BUILD_GUI=ON \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build-gui --parallel
ctest --test-dir build-gui --output-on-failure
./build-gui/devclean_gui
```

The dashboard uses the existing `devclean_core` library for scanning, history,
insights, policy evaluation, cleanup planning, quarantine, manifests, and
restore. Opening or navigating the application never modifies cache contents.

## GUI module boundaries

The frontend is intentionally split into small modules:

- `DashboardWindow` owns navigation and presentation orchestration.
- `ScanTaskController` owns bounded asynchronous scan execution and Qt signals.
- `GuiPreferences` owns persistent theme, geometry, and worker preferences.
- `GuiFormat` owns presentation formatting without changing core values.
- `GrowthChart` owns measured-history rendering.

These modules do not implement filesystem traversal or deletion. All filesystem
operations continue through the existing scanner, policy, planner, cleaner,
manifest, and recovery APIs.

The application shell provides Overview, Storage Explorer, Cleanup, Analytics,
History, Profiles, Policies, Plugins, Settings, and Duplicates views. Scan modes
are direct Overview and toolbar actions; diagnostics are integrated into
Analytics; About & Legal is available from Help rather than occupying a main
workflow slot. The overview presents total usage, health, reclaimable storage, ecosystem
context, largest cache locations, measured history, recommendations, anomalies,
and recent activity. The scan view supports full, incremental, no-cache, and
user-selected directory scans without blocking the UI. Explorer supports global
search, sorting, and CSV export. Cleanup supports explicit multi-selection,
dry-run estimates, quarantine, manifests, and restore with conflict protection.
The storage explorer inspects actual cache entries, supports path search, opens
locations in the system file manager, and copies paths. Duplicate review uses the
read-only core detector and displays candidate paths, hashes, and reclaimable
space without offering automatic deletion.

Profiles and plugin enablement use the existing configuration and plugin APIs;
applying a profile or changing plugin state never deletes files. Settings persist
theme and worker preferences through Qt's platform settings backend. The command
palette is available with Ctrl+K, and the diagnostics view exposes measured scan
metrics such as files, directories, bytes, errors, workers, and metadata hits.

Qt Charts is not required: the compact history chart is painted with Qt Widgets,
reducing dependencies and packaging complexity. Qt 6 is preferred for its
maintained cross-platform Widgets API, native accessibility integration, and
straightforward CMake deployment on Linux, macOS, and Windows.
