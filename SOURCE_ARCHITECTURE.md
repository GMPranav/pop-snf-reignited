# Source architecture

## How the port works

The Android release of the game is a ShiVa3D engine library, `libS3DClient.so`, compiled for 32-bit ARM, plus an asset archive. There is no source code for it. The port:

1. loads the library into a 512 MB block of memory that stands for the ARM address space (`elf32/`);
2. points every function the library imports (libc, OpenGL ES, OpenAL, JNI) at a small trampoline that raises a supervisor call;
3. executes the ARM code with the Dynarmic JIT, and on each supervisor call runs the matching host function on the guest's registers and memory (`runtime/`, `bridge/`);
4. plays the role of the Android activity: start-up calls, one `engineRunOneFrame` per frame, input events and presentation (`host/`).

Guest execution is single-threaded and not re-entrant: a bridge function must not call back into guest code. The engine's own worker threads are disabled by a patch, which also makes it use its synchronous loaders.

## Source tree

| Path | Contents |
| :--- | :--- |
| `src/main.cpp` | Game start-up sequence and frame loop |
| `src/host/` | The game process around the engine |
| `src/engine/` | Knowledge about the engine binary: supported version, offsets, patch mechanism |
| `src/elf32/` | ARM ELF loader and relocations |
| `src/runtime/` | Dynarmic host, guest memory map, host-call profiler |
| `src/bridge/` | The functions the engine imports |
| `src/mods/` | Optional soft-mods |
| `src/debug/` | Scripted test runs (compiled only with `SNF_TEST_HARNESS`) |
| `src/launcher/` | `PoPSnF_Launcher.exe` |
| `src/common/` | Code shared by both programs |
| `src/res/` | Windows resource scripts, manifest, icons |
| `src/config.*`, `src/gpu_detect.*` | `config.ini` settings; GPU enumeration through DXGI |

### `host/`

| File | Responsibility |
| :--- | :--- |
| `engine_api` | Entry points of the engine, the Android start-up sequence, input calls, per-frame clean-up |
| `engine_state` | Reads engine objects each frame: telemetry, start-up fix-ups, in-game quit detection |
| `engine_patches` | The patches needed to run at all |
| `video` | Window, GL context, letterboxing, choice of frame pacing |
| `frame_pacing` | Presentation and the frame limiter |
| `input_mapper`, `input_bindings` | SDL events to engine input; one table maps binds to Android keycodes |
| `perf_profiler` | `logs/perf_<date>.log` |
| `log_tee`, `watchdog`, `screenshots`, `startup_splash`, `win32_platform` | Debug log files, stuck-frame reports, captures, splash, Windows specifics |

### `bridge/`

| File | Responsibility |
| :--- | :--- |
| `bridge_libc.c` | Name to handler table for libc, time, process and stubbed calls |
| `android_fs.c` | Android conventions: the layout of `struct stat`, and the system font folder, served from a Windows font |
| `guest_context.c` | Registers of the current call, debug switch, scene context for diagnostics |
| `guest_heap.c` | `malloc` family: segregated free lists with boundary-tag coalescing; leak and churn reports |
| `vfs_stk.c` | File handles: real files, virtual `S3DMain.stk` handles, in-memory temporary files, path mapping |
| `libc_fs.c` | `fopen`, `stat`, directory calls and friends; missing-asset report |
| `libc_string.c`, `libc_printf_math.c` | Strings and ctype; guest `printf`/`scanf` and math |
| `libc_comparators.c` | `qsort`, with the engine's unexported comparators re-implemented natively |
| `bridge_gles.c`, `gles/` | OpenGL ES 2.0 on desktop OpenGL: entry points, ETC1 decoding, shader translation, offscreen framebuffer, screenshots |
| `bridge_openal.c` | OpenAL |
| `bridge_jni.c` | Fake `JavaVM` / `JNIEnv` tables and a method registry answering the engine's Java calls |

### `mods/`

Each soft-mod is switched in `config.ini` (`[Mods]`). Code changes are in `soft_mod_patches.cpp` (Clean Shop also injects two small ARM routines). The per-frame HUD changes, in `soft_mods.cpp`, find elements by tag through `hud_tree.h` and clear their visible and active flags. Texture replacements happen when the engine uploads the texture. `soft_mods.cpp` also tracks whether gameplay is active, which decides if mouse buttons act as game actions.

### `launcher/`

`launcher_main.cpp` (window and loop), `launcher_views.cpp` (pages), `launcher_theme.cpp` (look, embedded art), `key_binding.cpp` (rebinding, conflict swapping, Escape handling, undo history), `launcher_system.cpp` (file picker, extraction thread, starting the game, save data) and `extractor.cpp` (APK to game files).

### `common/`

SHA-256 (Windows CNG), the BMP writer, the language table, embedded resource loading and the per-executable Windows display settings.

## Guest address space (512 MB)

Fixed regions are declared in [`src/runtime/guest_memory_map.h`](src/runtime/guest_memory_map.h), which fails the build if two overlap.

| Range | Use |
| :--- | :--- |
| `0x00000800` | Halt sentinel: return address of host-to-guest calls |
| `0x00004000 - 0x00005FFF` | Fake `JavaVM` and `JNIEnv` tables |
| `0x00006000 - 0x000063FF` | Start-up strings (version, directory, language) |
| `0x00007000 - 0x000072FF` | AI event strings, touch event buffer |
| `0x00008000 - 0x0000840F` | Static libc results (`localtime`, `strerror`, `readdir`, `errno`) |
| `0x00009000 - 0x0000B5FF` | `glGetString` results |
| `0x00010000 - 0x00013FFF` | Import trampolines (`SVC #n; BX LR`) |
| `0x00030000 - 0x0003FFFF` | Imported data objects (`__stack_chk_guard`, `_ctype_`, `__sF`, ...) |
| `0x00040000 - 0x000403FF` | Routines injected by Clean Shop and their counters |
| `0x01000000 - ...` | `libS3DClient.so` (ends below `0x01C00000`) |
| `0x01FF0000 - 0x01FFEFFF` | Ring buffer for JNI strings |
| `0x02000000 - 0x1DFFFFFF` | Guest heap (448 MB; gameplay uses a few dozen) |
| `0x1E000000 - 0x1FFFFFFF` | Guest stack (32 MB) |

## Depending on one engine build

`engine/engine_version.h` records the supported library's SHA-256. Three things depend on it:

- **Patches** (`host/engine_patches.cpp`, `mods/soft_mod_patches.cpp`) are tables of `{name, symbol or offset, original bytes, replacement}`. A table is verified completely before anything is written.
- **Static data offsets** (`engine/engine_layout.h`): the `ClientEngine` pointer, graphics driver id, comparator addresses and the allocator return address.
- **Structure offsets** used where engine objects are read (`host/engine_state.cpp`, `mods/`, `libc_comparators.c`).

The LiveSplit autosplitter (`PoPSnF_LiveSplit.asl`, kept outside the repository) reads the same structures from outside the process. It finds guest memory through the executable's exported `g_guest_memory_base` symbol, so that export must keep its name.

## One frame

```mermaid
sequenceDiagram
    participant Main as main.cpp
    participant Host as host/
    participant Engine as libS3DClient.so (JIT)
    participant GL as bridge_gles
    Main->>Host: poll SDL events
    Host->>Engine: key, mouse and touch calls
    Main->>Engine: engineRunOneFrame
    Engine->>GL: OpenGL ES calls
    Main->>Host: present_frame (resolve, wait, swap)
    Main->>Host: read engine state, apply soft-mods and fix-ups
    Main->>Engine: reset script string pool and temporary handles
    Main->>Host: limit frame rate, record timings
```

## Adding to it

- **A missing import** shows up as `[TRANSLATOR MISSING] Unhandled SVC` with the function name. Add a handler and its table entry in the matching bridge.
- **A new patch**: add a `GuestPatch` with the original bytes (`tools/dump_symbols.py` helps locate sites) and run `test_engine_image`.
- **A new soft-mod**: a flag in `GameConfig` and `soft_mods_config_t`, a checkbox in `draw_mods_tab`, and the patch or HUD pass.

## Terms

| Term | Meaning |
| :--- | :--- |
| Guest / host | The emulated ARM program and memory / the Windows process running it |
| JIT | Translating machine code while the program runs |
| SVC | ARM supervisor call; here, how guest code reaches host functions |
| Relocation | Fixing up addresses in a library when it is loaded |
| STK / SMF | ShiVa3D asset archive |
| ETC1 | The compressed texture format of the Android assets |
