# Plugin Guide

## Location

Plugin files are loaded from:

- Linux/macOS: `~/.config/devclean/plugins`
- Windows: `%APPDATA%/devclean/plugins`

Each plugin is a single JSON file. Version 2 files contain a `plugin` metadata object and a `caches` array; the older single-cache JSON format remains supported.

Use the management commands:

```text
devclean plugin list
devclean plugin info <id>
devclean plugin validate <path>
devclean plugin enable <id>
devclean plugin disable <id>
```

Enable/disable changes only configuration. Plugins are declarative and are never executed as code. Their cache definitions enter the normal scanner, policy engine and cleanup planner.

## Supported fields

```json
{
  "name": "tool-cache",
  "category": "build",
  "description": "Custom build cache",
  "enabled": true,
  "priority": 5,
  "aliases": ["tool"],
  "environmentVariables": ["TOOL_CACHE_DIR"],
  "osSupport": ["linux", "windows"],
  "path": "/absolute/path/to/cache",
  "cachePaths": ["/absolute/path/to/cache-alt"]
}
```

## Validation

Plugins are rejected when:

- `name` contains unsafe characters
- the cache path is relative
- the cache path contains `..`
- the cache path points to a protected directory
- the platform-specific primary path is missing

Version 2 additionally requires a unique identifier, semantic-like version string,
DevClean API version `2` (or `2.x`), supported platform declarations, a supported
safety classification, and only these capabilities: `cache-discovery`,
`metadata-inspection`, `analysis-contribution`, and `report-extension`. Delete or
unrestricted filesystem capabilities are rejected. Duplicate plugin IDs and cache
names are rejected. Optional configuration pins versions and `sha256` file
integrity digests for installed plugins.

## Best practices

- Keep plugin names stable and lowercase
- Prefer one plugin file per tool cache
- Use absolute cache paths only
- Keep aliases short and unique
- Treat `cachePaths` as supplementary lookup paths, not overrides for protected paths
