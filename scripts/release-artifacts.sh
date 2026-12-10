#!/usr/bin/env bash
set -euo pipefail

build_dir="${1:-build-release}"
output_dir="${2:-release-artifacts}"
mkdir -p "$output_dir"
find "$output_dir" -maxdepth 1 -type f \
  \( -name '*.deb' -o -name '*.rpm' -o -name '*.tar.gz' -o -name '*.tgz' -o -name '*.zip' -o -name 'SHA256SUMS' -o -name 'release-manifest.json' -o -name 'devclean-sbom.spdx.json' \) \
  -delete
if [[ -n "${DEVCLEAN_CPACK_GENERATOR:-}" ]]; then
    cpack --config "$build_dir/CPackConfig.cmake" -G "$DEVCLEAN_CPACK_GENERATOR" -B "$output_dir"
else
    cpack --config "$build_dir/CPackConfig.cmake" -B "$output_dir"
fi

if command -v sha256sum >/dev/null 2>&1; then
    (cd "$output_dir" && sha256sum -- *.deb *.rpm *.tar.gz *.tgz *.zip 2>/dev/null || true) | sort -k2 > "$output_dir/SHA256SUMS"
else
    (cd "$output_dir" && shasum -a 256 -- *.deb *.rpm *.tar.gz *.tgz *.zip 2>/dev/null || true) | sort -k2 > "$output_dir/SHA256SUMS"
fi

python3 - "$output_dir" <<'PY'
import hashlib
import json
import pathlib
import re
import sys

out = pathlib.Path(sys.argv[1])
cmake_text = pathlib.Path("CMakeLists.txt").read_text()
version_match = re.search(r"project\(devclean VERSION ([0-9A-Za-z.+-]+)", cmake_text)
version = version_match.group(1) if version_match else "unknown"
packages = [{"SPDXID": "SPDXRef-Package-devclean", "name": "devclean", "versionInfo": version, "licenseConcluded": "MIT"}]
manifest = []
for path in sorted(out.iterdir()):
    if path.is_file() and path.name not in {"SHA256SUMS", "release-manifest.json", "devclean-sbom.spdx.json"}:
        manifest.append({"name": path.name, "size": path.stat().st_size, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
try:
    dependency_file = pathlib.Path("vcpkg.json")
    dependency_data = json.loads(dependency_file.read_text())
    for dependency in dependency_data.get("dependencies", []):
        name = dependency if isinstance(dependency, str) else dependency.get("name", "unknown")
        packages.append({"SPDXID": "SPDXRef-Package-" + name, "name": name, "versionInfo": "declared by vcpkg manifest", "licenseConcluded": "NOASSERTION"})
except (OSError, json.JSONDecodeError):
    pass
(out / "release-manifest.json").write_text(json.dumps({"schemaVersion": 1, "artifacts": manifest}, indent=2) + "\n")
(out / "devclean-sbom.spdx.json").write_text(json.dumps({
    "spdxVersion": "SPDX-2.3", "SPDXID": "SPDXRef-DOCUMENT", "name": "devclean-release",
    "documentNamespace": "https://github.com/ChinmayBansal010/devclean/releases",
    "creationInfo": {"createdBy": ["Tool: devclean release-artifacts.sh"]}, "packages": packages
}, indent=2) + "\n")
PY

echo "Release artifacts written to $output_dir"
