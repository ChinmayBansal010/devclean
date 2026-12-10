# Security Model

`devclean` performs filesystem operations with potentially destructive consequences, so safety is a core architectural concern.

## Trust boundaries

Cache definitions, plugin metadata, configuration files, and filesystem paths should be treated as untrusted inputs.

## Path validation

Before deletion, a candidate must be normalized and checked against protected locations. Symbolic links and path traversal must not be allowed to redirect cleanup outside the intended cache root.

## Process awareness

A cache associated with an active development tool should be treated conservatively. Safe mode should reject uncertain active-state decisions rather than guessing.

## Auditability

Cleanup manifests and structured reports should make it possible to understand what was planned, what was executed, and what was skipped.

## Release-audit limitations

The current implementation validates symlinks and Windows reparse points during
cleanup-tree inspection, but it does not use descriptor-relative `openat`/`unlinkat`
or an equivalent Windows handle-based transaction. Cleanup therefore remains
conservative against ordinary path substitution, but cannot provide a complete
elimination of all time-of-check/time-of-use races.

Network/removable-filesystem detection is conservative on Linux/macOS path classes;
Windows currently lacks equivalent volume-type detection and must not be described
as fully validated for removable or network volumes until that coverage exists.

Restore manifests are untrusted input. Malformed JSON is rejected, but restore-path
exception handling and collision handling require additional hardening before a
DevClean 2.0 production approval.
