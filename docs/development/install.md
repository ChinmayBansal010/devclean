# Local installation

After a successful build, install the executable into a user-local directory without requiring root:

```bash
scripts/install-local.sh
```

The default destination is `$HOME/.local/bin`. A custom prefix can be supplied as the first argument.

CPack packages install the executable, man page, MIT license, Bash/Fish/Zsh
completions, and example metadata under the platform-appropriate prefix. User
configuration remains outside the package: `~/.config/devclean` on Linux/macOS
and `%APPDATA%/devclean` on Windows. Package removal removes installed files but
does not remove user configuration, quarantine data, scan history, or manifests.

Release artifacts include DEB, RPM, portable Linux archives, macOS archives, and
Windows ZIP packages. Windows uses ZIP distribution rather than an installer so
the release remains dependency-light and uninstall is simply removal of the
installed directory.

The dashboard is optional and is packaged only when built with
`DEVCLEAN_BUILD_GUI=ON`; Qt 6 Widgets is then a runtime/build requirement for
that frontend. CLI packages do not require Qt.
