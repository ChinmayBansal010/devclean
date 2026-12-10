# CI and automation

CI commands never prompt and always emit JSON:

```bash
devclean ci scan
devclean ci analyze
devclean ci report --format json
devclean ci clean --dry-run
```

`ci clean` is preview-only unless the caller supplies the explicit
`--authorize-cleanup` flag. A non-dry cleanup also requires the normal policy and
path safety checks. `--target`, `--safe`, `--exclude`, `--threads`, and scan cache
options remain available. Exit codes are `0` for success, `1` for operation
failure, `2` for invalid usage or missing destructive authorization, and `130`
for interruption.

## Pipeline examples

GitHub Actions:

```yaml
- name: DevClean report
  run: devclean ci report --format json > devclean-report.json
```

GitLab CI:

```yaml
devclean:
  script:
    - devclean ci scan > devclean-scan.json
  artifacts:
    paths: [devclean-scan.json]
```

Azure Pipelines:

```yaml
- script: devclean ci analyze > $(Build.ArtifactStagingDirectory)/devclean.json
  displayName: DevClean analysis
```

Jenkins:

```groovy
stage('DevClean') {
  steps { sh 'devclean ci report --format json > devclean-report.json' }
  post { always { archiveArtifacts artifacts: 'devclean-report.json' } }
}
```

These examples only write workspace reports. DevClean does not modify pipeline
configuration or install itself on a build agent.
