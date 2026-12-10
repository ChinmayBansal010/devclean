# Release checklist

- Update the version in the project metadata.
- Run a clean Debug build and CTest.
- Run a clean Release build and CTest.
- Exercise `--version`, `--help`, scan, stats, analyze, and dry-run clean.
- Build the CPack package.
- Run `scripts/release-artifacts.sh` and verify `SHA256SUMS`, `release-manifest.json`, and the SPDX SBOM.
- Verify package contents, install into a clean prefix, exercise `devclean --version`, and uninstall without removing user configuration.
- Confirm tag version, CMake project version, vcpkg manifest, package metadata, man page, and completion metadata agree.
- Review the changelog for user-visible changes.
