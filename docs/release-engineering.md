# Release engineering

DevClean uses CMake/CPack for distribution. The configured release matrix covers Linux
GCC, Linux Clang, macOS Clang, and Windows MSVC. Linux publishes DEB, RPM, and
portable TGZ/ZIP archives; macOS publishes TGZ/ZIP archives; Windows publishes
ZIP. A Windows installer is intentionally not added because the portable ZIP
has no runtime installer dependency and has a clean removal model.

The matrix is CI configuration, not evidence of a local cross-platform release
verification. A stable release requires successful CI runs on every listed target;
the current audit environment only executed Linux GCC builds.

The release workflow is intended to run build, test, installation, packaging, checksum,
manifest, and SBOM steps before creating a stable GitHub release. Stable release
creation depends on all matrix package jobs and sanitizer validation. Signing is
not enabled until signing credentials are configured; no artifact is described
as signed without an actual verified signature.

`scripts/release-artifacts.sh` generates:

- `SHA256SUMS` using SHA-256.
- `release-manifest.json` with artifact names, sizes, and hashes.
- `devclean-sbom.spdx.json` listing DevClean and declared vcpkg dependencies.

The SBOM is intentionally conservative: dependency versions are marked as
manifest-declared when the local dependency inventory does not provide a pinned
version. Build inputs should be pinned through the repository's vcpkg baseline
and `SOURCE_DATE_EPOCH` should be set by release automation for reproducibility.

The Homebrew formula intentionally omits a source checksum until the tagged
source archive is published; the release workflow's `SHA256SUMS` is authoritative
for published binary artifacts and should be used to update downstream formulas.
