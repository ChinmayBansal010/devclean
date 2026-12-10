# Performance Notes

`devclean` is designed to keep cache discovery predictable while avoiding unnecessary work during normal CLI use.

## Scanning

- Cache definitions are resolved through the registry before filesystem traversal.
- Results are collected once and reused by command-level filtering and sorting.
- JSON output is generated from the same scan results as human-readable output.
- Scan history stores bounded snapshots so repeated scans do not grow without limit.
- The default scan remains a full scan for compatibility. `--incremental` performs a
  complete metadata traversal, validates cached entry metadata, and reuses aggregate
  measurements only when every tracked entry still matches. Directory timestamps are
  never treated as proof that a tree is unchanged.
- This is currently an accuracy-oriented incremental mode, not a guaranteed
  traversal-speed optimization: the implementation still enumerates the tree to
  validate entries. A release must not advertise faster warm scans without measured
  metadata-hit and wall-clock evidence.
- Scan metadata is stored as one bounded current snapshot per cache under the DevClean
  configuration directory. It records relative paths, sizes, modification ticks, and
  filesystem identity values where the platform exposes them. Renames are inferred from
  stable identity pairs when available; ambiguous identity results force a miss.
- `--no-cache` disables metadata reuse and persistence. Network/removable-style paths
  are handled conservatively and do not reuse metadata.

## Scan profiling

Every scan records duration, visited files/directories, inspected bytes, filesystem
errors, worker count, metadata hits/misses, change counts, per-category timing, and the
slowest cache locations. `scan --json` and `stats --json` expose these measurements.

Scanning uses a bounded cache-level worker pool. Results are collected in registry order
after worker completion, so concurrency does not change output ordering or growth
calculation. The worker limit defaults to the smaller of hardware concurrency, eight,
and the number of selected caches; `--threads <n>` provides an explicit lower bound.

SQLite was evaluated for Phase 2 and intentionally not introduced. The scanner only
needs one current metadata snapshot per cache, and JSON keeps the existing dependency
surface and corruption behavior simple. Metadata files are atomically replaced and can
be discarded with `--no-cache` or by removing the scan-cache directory.

## Cleanup

Cleanup should normally start with `--dry-run`. The safety layer rejects protected locations before recursive deletion is attempted.

## Large cache trees

Filesystem traversal cost is primarily proportional to the number of files and directories encountered. For large caches, targeting a specific ecosystem or using exclusions can reduce unnecessary traversal.

## Diagnostics

Use `--verbose` for additional command progress and `stats --json` when integrating measurements into scripts or dashboards.

Performance-sensitive changes should be validated with the repository benchmark target and the normal CTest suite before release.

The benchmark target reports cold full-scan and warm incremental-scan timings, visited
entries, inspected bytes, metadata hit/miss counts, resident memory where available,
and cleanup timing. It reports observed values only; it does not assert fabricated
throughput targets. The current release audit observed zero metadata hits in the
benchmark warm runs, so the benchmark currently exposes a validation gap rather than
proving an incremental speedup.
