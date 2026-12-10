# Plugin repository format

DevClean does not download or execute third-party code. A community repository is
an ordinary, reviewable collection of versioned JSON plugin files plus an index:

```json
{
  "plugins": [
    {
      "id": "example-build",
      "version": "1.0.0",
      "url": "https://example.invalid/example-build-1.0.0.json",
      "sha256": "sha256:<64 lowercase hexadecimal characters>",
      "supportedApiVersions": ["2"],
      "platforms": ["linux", "macos", "windows"]
    }
  ]
}
```

Installation is intentionally an explicit operator workflow: review the JSON,
verify the pinned SHA-256 digest out of band, copy it into the local plugin
directory, and run `devclean plugin validate <path>`. Updates create a new pinned
version and are validated before replacing the old file. Removal is a file
operation performed by the user; DevClean never removes a plugin automatically.

`pluginVersionPins` and `pluginIntegrityPins` in configuration enforce selected
versions and the loader-computed SHA-256 digest for installed files. A mismatch
prevents registration. Repository metadata may be signed by a future distribution
tool, but the core remains safe without a network client or executable plugin
sandbox.
