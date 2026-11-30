# Workspace guide

Folder layout, runtime files, testing and rules for contributors. Building is covered in [SETUP.md](SETUP.md), the code in [SOURCE_ARCHITECTURE.md](SOURCE_ARCHITECTURE.md).

## Folders

| Path | Tracked | Contents |
| :--- | :--- | :--- |
| `src/` | yes | The game and launcher source |
| `assets/` | yes | Binary files embedded into the executables (launcher artwork and logo, title logo texture) |
| `tests/` | yes | Unit tests (CTest) |
| `tools/` | scripts only | Utility scripts; `setup.ps1` also puts the toolchain here |
| `third_party/` | yes | Vendored libraries: Dear ImGui, miniz, stb_image, SDL2, OpenAL Soft, Dynarmic |
| `build_app/` | no | CMake build directory |
| `game/` | no | The runtime folder |
| `ref_assets/`, `scratch/`, `screenshots/` | no | Local reference dumps, throwaway analysis, test captures |

## The runtime folder (`game/`)

| Item | Description |
| :--- | :--- |
| `PoPSnF_Launcher.exe` | Asset extraction, settings, save reset, starts the game |
| `PoPSnF_Reignited.exe` | The game |
| `SDL2.dll`, `OpenAL32.dll` | Runtime libraries |
| `libS3DClient.so`, `S3DMain.stk`, `app_splash.png` | Extracted from your APK |
| `config.ini` | Settings, written by the launcher |
| `Saves/` | `POP2SaveData.sts` |
| `logs/`, `pop_pc.log` | Debug and performance logs |
| `Cache/` | Created by the engine |

Both executables set their working directory to their own folder. A loose file placed in `game/` under the same path as an asset in `S3DMain.stk` overrides it, which is how file mods work; for normal play there should be no `Resources/`, `Models/`, `Scenes/` or `Games/` folders.

Some settings exist only in `config.ini`: `VSyncMode` (0 auto, 1 driver swap interval, 2 compositor pacing), `PresentDelayMs` (0-12), `PerfLog` and `PerfProfile`.

## Tests

### Unit tests

```powershell
.\build.ps1 -test
```

They need no game files. When `game/libS3DClient.so` exists (or `-DSNF_TEST_SO=<path>` is given to CMake), `test_engine_image` also loads the real library and verifies every binary patch against it.

| Test | Covers |
| :--- | :--- |
| `test_elf32_loader` | Mapping, relocations, imports, symbol lookup (synthetic library) |
| `test_guest_heap` | Guest allocator: reuse, coalescing, `realloc`, `memalign`, exhaustion |
| `test_guest_patch` | Patch verification and ARM branch encoding |
| `test_gles_codecs` | ETC1 decoding and shader translation |
| `test_config` | `config.ini` round trip, bind names, clamping |
| `test_input_bindings` | Bind to engine keycode mapping |
| `test_common` | SHA-256, BMP writer, languages, GPU preference string |
| `test_extractor` | APK extraction, optional splash, non-ASCII paths |
| `test_engine_image` | Real engine hash and patch sites |

### Scripted game runs

Available in debug builds, or release builds made with `-harness`. They open a window, play a script and exit. Screenshots are taken when `--debug` is also given.

| Command (after `.\game\PoPSnF_Reignited.exe --debug`) | What it does |
| :--- | :--- |
| `--frames 400` | Runs 400 frames and exits |
| `--menu coins` | Opens the store; also `world_map`, `settings`, `extras` |
| `--menu new_game --action level1_play --frames 1750` | Plays the intro, then moves, jumps, attacks, blocks and rolls in level 1 |
| `--action quit` | Back, then confirms quitting |
| `--action back`, `inventory`, `store_tab`, `level1`, `friends`, `weapons`, `potions`, `combos`, `bundles`, `buy_sword`, `achievements` | A single click |
| `--action esc`, `confirm`, `tab_next`, `tab_prev` | A single key press |
| `--tap-frame 70`, `--screenshot-interval 100` | Extra tap; periodic screenshots |

The click coordinates assume a 1280x720 render resolution. The runs write to the folder they start in, including saves: use a copy of `game/` if yours matter.

### Launcher command line

| Command (after `.\game\PoPSnF_Launcher.exe`) | What it does |
| :--- | :--- |
| `--extract <apk>` | Extracts the game assets without a window |
| `--screenshot <file.bmp>` | Saves a picture of the main page and exits |
| `--settings-screenshot`, `--controls-screenshot`, `--controls-rebind-screenshot`, `--mods-screenshot`, `--savedata-screenshot`, `--screenshot-reset-confirm` `<file.bmp>` | The same for the other pages |
| `--debug` | Starts the game with `--debug` |

## Utility scripts (`tools/`)

| Script | Purpose |
| :--- | :--- |
| `unpack_stk.py` | Unpacks and checksums `S3DMain.stk` |
| `dump_symbols.py` | Imported and exported symbols of the engine library |
| `dump_elf_info.py` | Its ELF headers, segments and relocation counts |
| `phone_capture.py`, `record_level1.py` | Reference captures from an Android phone over adb |

## Rules for contributors

1. Keep the repository root clean: captures go to `screenshots/`, experiments to `scratch/`, runtime files to `game/`.
2. Never commit game files, extracted assets or captures of them.
3. A fixed guest address goes in `src/runtime/guest_memory_map.h` (with its overlap check), an engine offset in `src/engine/engine_layout.h`.
4. Change the engine binary only through a `GuestPatch` that states the original bytes.
5. Code under `src/` builds without warnings (`-Wall -Wextra -Wno-unused-parameter`).
6. Run the unit tests before committing; CI builds and tests every push from a fresh clone.
7. Increment `BUILD_NUMBER` and `BUILD_TAG` in `src/build_version.h` for notable changes.
