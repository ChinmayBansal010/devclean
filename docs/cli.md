# CLI Reference

## Command shape

```text
devclean <command> [targets...] [options]
```

Targets can be cache names or aliases. When no target is supplied, the command uses the configured cache catalog.

## Version and help

```bash
devclean version
devclean --version
devclean -V
devclean --help
devclean -h
```

`--version` and `-V` print the installed version without requiring a command. `--help` and `-h` display the command reference.

## Scan

```bash
devclean scan
devclean scan python cargo
devclean scan --category python
devclean scan --active-only
devclean scan --min-size 250MB
devclean scan --max-size 2GB
devclean scan --min-size 250MB --max-size 2GB
devclean scan --sort size --reverse
devclean scan --exclude npm --exclude yarn
devclean scan --json
devclean scan --full
devclean scan --incremental
devclean scan --no-cache
devclean duplicates
devclean duplicates --category cpp
devclean duplicates --report json --hash full
```

`scan` resolves configured cache locations, reports discovered size and file counts, records a scan snapshot, and applies category, activity, size, exclusion, and sort filters to the displayed results.

`--min-size` and `--max-size` accept whole-byte values and binary units such as `512KB`, `250MB`, `2GB`, and `1TB`. When both are supplied, only found caches inside the inclusive size range are included.

## Analyze

```bash
devclean analyze
devclean analyze --active-only
devclean analyze --min-size 250MB --max-size 2GB --report json
devclean analyze --report markdown
```

Use `--report` when the output needs to be consumed by another tool or saved as documentation. Analysis respects the same activity and size-range filters as scanning.

`analyze` now includes a health score, recent growth trend, and ranked cleanup recommendations in its default output and structured reports.

## Recommend

```bash
devclean recommend
devclean recommend --json
devclean recommend --active-only --min-size 250MB
```

`recommend` focuses on the highest-value cleanup opportunities. It shows the cache health score, recent growth, and an ordered list of cleanup actions.

## Dashboard

```bash
devclean dashboard
devclean dashboard --json
```

`dashboard` opens an interactive terminal view with a live health score, trend history, and cleanup recommendations. Press Enter to refresh the scan and `q` to exit.
The dashboard also supports `j`/`k` or the arrow keys to move between recommendations, `a` to toggle auto-refresh, and `home`/`end` to jump to the first or last recommendation.

## Statistics

```bash
devclean stats
devclean stats --active-only --min-size 1GB --max-size 4GB
devclean stats --json
devclean stats --incremental
devclean history
devclean history --details
devclean restore <operation-id>
```

`stats` summarizes total disk usage, files, directories, largest caches, category totals, health score, and growth trend for the selected cache set.

`duplicates` is read-only. It groups files by size before applying the selected streaming
hash strategy (`auto`, `quick`, `full`, or `none`) and excludes hard-linked content from
reclaimable-byte estimates. It never deletes candidates.

## Cleanup

```bash
devclean clean --dry-run
devclean clean --dry-run python
devclean clean --dry-run --min-size 500MB --max-size 2GB --sort size --reverse
devclean clean --force --active-only --exclude npm
```

Use `--dry-run` before destructive cleanup. `--force` bypasses interactive confirmation where the command permits it. Protected locations remain blocked by the safety layer.

Normal cleanup records an operation manifest and quarantines selected data before it is
considered recoverable. The command prints the operation ID. Use `devclean history
--details` to inspect targets and errors, then `devclean restore <operation-id>` to
restore an operation. Restore refuses to overwrite an existing original path; `--force`
explicitly permits the conflict to be moved into a separate conflict area first.

## Common options

| Option | Purpose |
| --- | --- |
| `--category <name>` | Filter by cache category |
| `--exclude <name>` | Exclude a cache from the operation |
| `--active-only` | Include only caches associated with installed/active tools |
| `--min-size <size>` | Include only found caches at or above a size threshold |
| `--max-size <size>` | Include only found caches at or below a size threshold |
| `--sort <name>` | Sort output by name, size, or modification time |
| `--reverse` | Reverse the selected sort order |
| `--full` | Force a complete scan and ignore incremental metadata |
| `--incremental` | Validate and reuse eligible persisted scan metadata |
| `--no-cache` | Disable scan metadata reuse and persistence |
| `--threads <n>` | Set the bounded scan worker count, capped at eight |
| `--json` | Emit machine-readable JSON |
| `--verbose` | Show additional operation progress |
| `--dry-run` | Preview cleanup without deleting data |
| `--force` | Skip interactive cleanup confirmation |
| `--details` | Include per-target cleanup manifest details in `history` output |
| `--help`, `-h` | Show command help |
| `--version`, `-V` | Print the current version |

Profile management:

```text
devclean profile list
devclean profile show cpp
devclean profile apply python
devclean profile reset
```

Applying or resetting a profile only updates configuration; it never deletes files. Profiles provide conservative include, retention, minimum-age and safety defaults. Global policy rules, profile overrides, category retention, per-tool rules and cleanup budgets are evaluated deterministically and reported with recommendations.

CI and watch commands:

```text
devclean ci scan
devclean ci analyze
devclean ci report --format json
devclean ci clean --dry-run
devclean watch --interval 5m --threshold 10GB
```

CI commands are non-interactive and JSON-producing. Destructive CI cleanup
requires `--authorize-cleanup`; `--force` alone is not sufficient.

## Configuration

The configuration file is loaded from `~/.config/devclean/config.json` on Linux/macOS and `%APPDATA%/devclean/config.json` on Windows. See the main README for the supported schema and custom cache configuration.
