# Dependencies and provenance

The application has no runtime network dependency. Source dependencies are vendored:

| Dependency | Version | License | Source |
|---|---|---|---|
| nlohmann/json | 3.12.0 | MIT | https://github.com/nlohmann/json/tree/v3.12.0 |
| Catch2 (tests only) | 2.13.10 | Boost Software License 1.0 | https://github.com/catchorg/Catch2/tree/v2.13.10 |
| LLVM-MinGW C++ runtime / toolchain | 20261117 / LLVM 23.1.6 | See included runtime licenses | https://github.com/mstorsjo/llvm-mingw/releases/tag/20261117 |

Compiler, CMake and Ninja downloads were verified against the SHA-256 digests supplied by the upstream GitHub release assets. `scripts/bootstrap-tools.ps1` pins those versions and hashes. The delivered executable does not launch any of those development tools.

Vendored single-header SHA-256:

- Catch2: `3725c0f0a75f376a5005dde31ead0feb8f7da7507644c201b814443de8355170`
- JSON: `aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`

License notices are in `docs/licenses`. Windows libraries are supplied by the operating system and are not redistributed.
