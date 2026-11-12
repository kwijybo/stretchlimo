# AGENTS.md

Stretch Limo is a Linux-first fork of Limo, a Qt5/C++23 mod manager. Flatpak is the primary distribution format.

## Build and verify

- Configure/build: `cmake -DCMAKE_BUILD_TYPE=Release -S . -B build && cmake --build build` (or `./build.sh`).
- Use a C++23 compiler with `<format>`, `std::views::enumerate`, and `std::chrono::clock_cast`. GCC 12 (Debian 12 default) is too old; GCC 14+ (used by the Flatpak SDK) works.
- Tests: reconfigure with `-DBUILD_TESTING=ON`, then build and run `ctest --test-dir build --output-on-failure`.
- Run one test/tag directly: `./build/tests/tests "Mods are added and removed"` or `./build/tests/tests "[deployer]"`. Tests use Catch2 3.
- The default native build expects a local `unrar/` directory with `libunrar.a` and `unrar/dll.hpp`; it is gitignored. Alternatively configure with `-DUSE_SYSTEM_LIBUNRAR=ON`. `-DIS_FLATPAK=ON` switches paths to `/app`.
- Native configure needs system `cpr` and `libloot` 0.27+ via `find_package`, in addition to the dependencies listed in the README's apt command. Building libloot needs Boost >=1.81 (for `boost::unordered_flat_map`).
- Catch2 must be v3 with CMake extras installed (`-DCATCH_INSTALL_EXTRAS=ON`); otherwise `include(Catch)` fails. Debian bookworm's Catch2 is v2 and its Boost is too old.
- CMake regenerates the tracked `src/core/consts.h` from `consts.h.in`, replacing the checked-in `1.3.0-sp` version with `PROJECT_VERSION`. Do not commit that change unless a version bump is intended.
- No CI, linter, formatter, or pre-commit config exists; verify by building and running tests.
- Flatpak: `./build-flatpak.sh` requires `flatpak-builder` and the SDK/runtime packages documented in the README. Output is `build/com.github.kwijybo.stretchlimo.flatpak`.
- Optional Nix environment: `.envrc` uses `use flake`; `nix develop` provides the toolchain from `flake.nix`.

## Architecture

- `src/core/` is Qt-free business logic (installers, deployers, backups, FOMOD, Nexus/LOOT/OpenMW handling), built as the `core` OBJECT library. Tests link only `core`; keep new core code free of Qt.
- `src/ui/` contains Qt Widgets UI and `ApplicationManager`, which wraps all applications and bridges to the UI via signals/slots. It is a singleton (constructing a second instance throws), intended for a worker thread; use `Qt::QueuedConnection`.
- `src/main.cpp` is the entrypoint and implements CLI modes (`-l`, `-d <app> -p <profile>`, nxm URL import) plus single-instance IPC.
- Runtime state: the app list lives in `QSettings("Limo")` (Linux: `~/.config/Limo.conf`; Flatpak: under `~/.var/app/com.github.kwijybo.stretchlimo/config`). Each app stores its state in `<staging>/lmm_mods.json`.
- Persisted deployer type strings are resolved only in `DeployerFactory`; register new deployer types there. Steam game presets are data files in `steam_app_configs/<steam_app_id>.json`.

## Conventions and testing

- Every source/UI/test file is explicitly listed in `CMakeLists.txt` (`CORE_SOURCES`, `PROJECT_SOURCES`) or `tests/CMakeLists.txt`; adding a `.cpp`/`.h`/`.ui` without updating those lists means it will not build/run. AUTOMOC/AUTOUIC/AUTORCC are enabled.
- Add Catch2 tests for new core behavior and list them in `tests/CMakeLists.txt`. Fixtures live in `tests/data`; the source path is baked into `test_utils.h` at configure time.
- Tests mutate tracked fixture data under `tests/data` (for example, `resetAppDir()` removes and recopies `tests/data/app`); check `git status` after running them and use `git restore -- tests/data` to reset. Some ctest cases are filesystem-order dependent, and `tests/data/target/root_level/3` is absent because Git cannot track empty directories; this checkout reports 12/60 failures from a clean fixture, so do not assume every ctest failure is a regression.
- Match existing style: 2-space indentation, Allman braces, camelCase methods, trailing-underscore members, and Doxygen `/*! ... */` comments in headers. Existing code commonly aliases `std::filesystem` as `sfs` and ranges/view namespaces as `str`/`stv`.
- Rebuild native and flatpak after every round.
- Commit your changes every time. Do NOT push to remote unless instructed.
