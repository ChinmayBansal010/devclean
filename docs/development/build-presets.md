# Build presets

The repository provides `debug`, `release`, and `release-vcpkg` CMake presets.

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Release builds use the same vcpkg toolchain:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

For a dependency-managed release build:

```bash
cmake --preset release-vcpkg
cmake --build --preset release-vcpkg
ctest --preset release-vcpkg
```

The CI matrix additionally builds GCC, Clang, Apple Clang, and MSVC variants.
