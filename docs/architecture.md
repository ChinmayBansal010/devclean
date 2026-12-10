# Architecture

## Overview

`devclean` is organized around a small set of stable modules:

- `core`: application startup, argument parsing, config loading, command dispatch, scan history
- `scanner`: cache registry, plugin loading, scan orchestration, scan result structures
- `cleaner`: deletion orchestration
- `platform`: filesystem and runtime/tool detection
- `commands`: user-facing command implementations
- `utils`: formatting, terminal helpers, threading utilities

## Cleanup operation lifecycle

Cleanup is separated into discovery, analysis, candidate selection, policy evaluation,
planning, and execution. `CleanupPlanner` produces deterministic items containing the
cache identifier, original path, measured bytes/files, reason, warnings, safety policy,
eligibility, and confirmation requirement.

Normal CLI cleanup writes an atomic manifest and moves eligible roots or stale files
into an operation-specific quarantine. This preserves the original directory structure
and allows `devclean restore <operation-id>` to restore data. A manifest is marked
recoverable only while its quarantine data exists. Legacy library deletion methods remain
available for compatibility but perform final path and tree validation and are permanent.

## Flow

1. `main` delegates to `Application`
2. `Application` delegates to `CommandDispatcher`
3. Commands load config and invoke `ScannerEngine` or `CleanEngine`
4. `ScannerEngine` merges built-in registry entries with config and plugin entries
5. `Filesystem` performs traversal and deletion work behind the platform abstraction

## Scan performance and incremental metadata

`ScannerEngine` keeps full scanning as the default and exposes explicit full,
incremental, and no-cache modes. Cache-level work is submitted to a bounded
`ThreadPool`; futures are consumed in cache-registry order for deterministic results.
Each filesystem traversal returns measurements and entry metadata in one pass. The
incremental mode compares the current entry set by relative path, size, timestamp, and
platform identity. Added, modified, deleted, and identity-preserving renamed entries
are counted. Only a complete unchanged snapshot may reuse cached aggregate values.

Metadata is persisted as one atomically replaced JSON snapshot per cache. It is not a
second history database and is invalidated for conservative network/removable-style
paths, incomplete scans, path changes, or malformed metadata. SQLite is deliberately
not a dependency because this bounded snapshot workload does not need relational
queries or indefinite retention.

## Design rules

- Cache definitions remain registry-driven
- Commands stay thin and mostly orchestrate
- Filesystem mutations go through `platform/Filesystem`
- Plugins can extend the registry but cannot bypass path validation
- Config migration must preserve backward compatibility

## Disk intelligence

`CacheInsights` derives measured daily, weekly, and monthly summaries from bounded
`ScanHistory` snapshots. It reports observed deltas separately from estimated forecasts,
and transparent anomalies include the observation, baseline, severity, confidence, and
next action. Recommendations retain the existing safety gate: inactive status and size
alone never make an active or warned cache safe.

`DuplicateDetector` first groups regular files by size, then applies a streaming FNV-based
content fingerprint using the selected strategy. Files are never loaded wholesale, hard
links are de-duplicated by platform file identity, and the `duplicates` command is
strictly read-only.

## Safety model

- Protected directories are never deleted
- Top-level and nested symlink/reparse-point cleanup is rejected
- Cleanup trees may not cross a filesystem/device boundary
- Paths must remain inside the authorized cache boundary after platform-aware normalization
- Plugin cache paths must be absolute and non-protected
- Custom cache definitions are filtered during config validation

## Performance notes

- Directory traversal collects file counts, size totals, and file-type sizes in one pass
- Scan history stores previous snapshots for lightweight growth reporting
- Registry merging avoids duplicate cache definitions by normalized name and alias

## CI and monitoring

`CiCommand` is a non-interactive orchestration boundary. It forces structured
JSON output, maps invalid or unauthorized CI operations to status 2, and keeps
destructive cleanup behind an explicit authorization flag. It reuses the normal
scanner, policy engine, planner, manifest and filesystem safety layers.

`watch` performs bounded scans at an explicit interval, records observations in
the existing persistent `ScanHistory`, emits terminal/JSON threshold alerts, and
checks the application interruption flag between waits. Scheduling is deliberately
documented as an OS-native, user-managed integration rather than a background
installer.

## Policy and developer profiles

`PolicyEngine` evaluates profile, global, category and per-tool rules in a fixed order. It returns matched rules, exclusion reasons, retention/age decisions, budgets and baseline safety checks so cleanup recommendations are deterministic and explainable. The policy-aware `CleanupPlanner` overload preserves the legacy planner API for existing integrations.

Built-in profiles are conservative data-only defaults. `ProfileCommand` changes only configuration; applying or resetting a profile never performs cleanup. Schema 4 stores active profiles, overrides and policy settings while the loader migrates older configuration files and normalizes invalid safety values safely.

## Optional graphical frontend

`DEVCLEAN_BUILD_GUI` adds `devclean_gui`, a Qt 6 Widgets executable linked to
`devclean_core`. `DashboardWindow` is a presentation adapter: it invokes the
same scanner, insights, policy-aware planner, manifests, quarantine and restore
functions used by CLI commands. It has no filesystem traversal or deletion
implementation of its own. The default build does not find or require Qt,
preserving the CLI-only deployment path.
