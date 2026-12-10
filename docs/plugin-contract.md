# Plugin Contract (API version 2)

Plugins extend cache discovery without requiring the core registry to know every ecosystem.

A plugin should provide a stable cache identity, category, candidate paths, and cleanup policy metadata. Plugin-provided paths must pass the same filesystem safety checks as built-in definitions.

## Compatibility

Plugins should avoid depending on internal implementation classes. The public contract should remain small enough that new scanner and reporting features do not require plugin rewrites.

## Failure isolation

A malformed or unavailable plugin should be reported as a plugin error and must not prevent built-in cache discovery.

## Versioned specification

See [`plugin-schema.json`](plugin-schema.json) and [`examples/plugin-v2.json`](../examples/plugin-v2.json). Metadata includes `id`, `displayName`, `version`, `author`, `description`, `supportedApiVersions`, `supportedPlatforms`, `requiredCapabilities`, and `safetyClassification`. Cache entries provide declarative paths, aliases, environment variables and categories.

## Security

Plugin data is untrusted configuration. Paths, identifiers, and optional metadata must be validated before entering the scan or cleanup pipeline.

The SDK deliberately has no deletion capability. Discovery and metadata are the
only filesystem-facing responsibilities; analysis and report contributions are
data contributions consumed by core code. All cleanup remains subject to
`CleanupPlanner`, `PolicyEngine`, and platform path safety checks.
