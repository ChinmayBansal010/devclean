# Plugins

Plugins are JSON cache definitions loaded from the user's devclean plugin directory. New plugins should follow `docs/plugin-schema.json` and use `examples/plugin-v2.json` as a starting point. Keep the identifier stable, pin the DevClean API version, declare only required capabilities, and use conservative safety classification.

Invalid names, duplicate identities, incompatible versions/platforms, unsupported capabilities, and unsafe paths are rejected before a plugin is registered. Do not submit executable plugin code; declarative definitions are preferred and third-party downloads are never automatically executed.
