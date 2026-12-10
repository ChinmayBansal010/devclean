# Scheduled scans and reports

Scheduled operation is opt-in and should invoke only `ci scan` or `ci report
--format json`. Do not schedule destructive cleanup unless the job explicitly
provides `--authorize-cleanup` and has a separately reviewed policy.

Recommended OS-native entries:

- Linux: a user `systemd` timer or `cron` entry invoking
  `devclean ci report --format json`.
- macOS: a user `launchd` agent with a fixed interval and an output file.
- Windows: Task Scheduler running `devclean.exe ci report --format json` under
  the intended user account.

Inspect schedules with the corresponding OS tool (`systemctl --user list-timers`,
`crontab -l`, `launchctl list`, or `schtasks /Query`). Remove them with the same
tool (`systemctl --user disable --now`, `crontab -e`, `launchctl bootout`, or
`schtasks /Delete`). DevClean does not create, change, or remove schedules
automatically, so installation and removal are explicit user actions.

For lightweight continuous monitoring, use `devclean watch --interval 5m
--threshold 10GB`. `--once` performs one observation and returns status `2` when
a configured threshold is exceeded. Monitoring snapshots use the existing
persistent scan history and can be stopped with SIGINT/SIGTERM.
