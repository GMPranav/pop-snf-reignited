<p align="center">
  <img src="https://github.com/user-attachments/assets/4e699269-2891-492f-ba04-183184f5f0b5" alt="Prince of Persia: Shadow and the Flame - Reignited" width="512" />
</p>

# Prince of Persia: Shadow and the Flame - Reignited

A Windows x64 PC port of the Android release of **Prince of Persia: The Shadow and the Flame** (ShiVa3D engine). The game's own ARMv7 library, `libS3DClient.so`, runs as a normal 64-bit Windows program through the Dynarmic JIT, with its Android, OpenGL ES, audio and file calls bridged to Windows. No Android emulator is involved.

**You need your own copy of the Android game (`.apk`).** No game files are distributed here.

---

## Playing

If you have a build of the port (the two `.exe` files with `SDL2.dll` and `OpenAL32.dll`):

1. Put them in a folder of their own and run `PoPSnF_Launcher.exe`.
2. Click **Extract Game Assets** and pick your `.apk`. The launcher writes `libS3DClient.so`, `S3DMain.stk` and the startup splash into that folder.
3. Click **Launch the game!**

The port supports one build of the engine library, identified by its SHA-256 ([`src/engine/engine_version.h`](src/engine/engine_version.h)). The launcher refuses an APK that holds a different one, and the game refuses to patch it.

## Building it yourself

From a fresh clone, in PowerShell, with your APK at hand:

```powershell
.\setup.ps1
```

```powershell
.\build.ps1 -apk "C:\path\to\your.apk"
```

```powershell
.\game\PoPSnF_Launcher.exe
```

`setup.ps1` downloads a portable toolchain into `tools\` and checks it against recorded SHA-256 sums; `build.ps1` compiles both programs into `game\` and extracts your APK there. [SETUP.md](SETUP.md) has the details.

---

## Features

- **Graphics**: 720p to 4K, borderless fullscreen, VSync or a frame rate limit, MSAA up to 8x, anisotropic filtering up to 16x, and graphics adapter selection on multi-GPU systems.
- **Languages**: English, Spanish, French, German, Italian, Portuguese, Russian, Japanese, Chinese, Korean, Arabic and Turkish (launcher, `Language = es` in `config.ini`, or `--lang es`). Chinese text uses the Microsoft YaHei or SimSun font installed with Windows.
- **Controls**: keyboard, mouse (buttons and wheel) and gamepad, all remappable. Rebinding a used input swaps the two; hold or double-tap `Escape` to bind `Escape` itself; `Ctrl+Z` / `Ctrl+Y` undo and redo.
- **Soft-mods** (each optional): remove the mobile promo buttons, coin purchase items, social buttons and on-screen touch controls (the potion count stays, under the coin counter).
- **Save data**: reset your progress from the launcher (a `.bak` copy is kept).

## Controls (default mappings)

| In-game action | Primary key | Secondary key | Gamepad |
| :--- | :--- | :--- | :--- |
| Move up / climb / menu up | `W` | `Up` | D-pad up / left stick |
| Move down / crouch / menu down | `S` | `Down` | D-pad down / left stick |
| Move left | `A` | `Left` | D-pad left / left stick |
| Move right | `D` | `Right` | D-pad right / left stick |
| Sword attack | `L` | | `X` / Square |
| Jump / forward slash | `J` | `Space` | `A` / Cross |
| Roll / interact / up slash | `Enter` | `Left Shift` | `B` / Circle |
| Stealth walk / block | `Q` | | `LB` / L1 |
| Healing potion | `E` | | `RB` / R1 |
| Back / cancel | `Escape` | | Back / Select |
| Pause | `P` | | Start / Menu |

The mouse works as a pointer in menus; its buttons and wheel act as bound actions only during gameplay. `F12` saves a screenshot to `screenshots\`.

## Command line

| Option | Effect |
| :--- | :--- |
| `--debug` | Console output, logs in `logs\`, frame and memory telemetry, performance log |
| `--lang <code>` | Override the language for this run |
| `--allow-unknown-engine` | Try an unsupported `libS3DClient.so`. Patch sites are still verified; expect crashes |

---

## How it fits together

```mermaid
flowchart TD
    Engine["libS3DClient.so (ARMv7 game engine)"] --> JIT["runtime: Dynarmic JIT"]
    JIT -->|graphics| GLES["bridge_gles: OpenGL ES 2 to desktop OpenGL"]
    JIT -->|files and memory| Libc["libc bridge: guest heap, virtual STK files"]
    JIT -->|sound| AL["bridge_openal: OpenAL Soft"]
    JIT -->|Android queries| JNI["bridge_jni: JavaVM and JNIEnv"]
    GLES --> Win["SDL2 window, OpenGL driver, audio device"]
    Libc --> Win
    AL --> Win
    Host["host: window, input, frame pacing, patches"] --> JIT
    Host --> Win
```

[SOURCE_ARCHITECTURE.md](SOURCE_ARCHITECTURE.md) explains each part and the guest memory map. [WORKSPACE_GUIDE.md](WORKSPACE_GUIDE.md) covers the folders, tests and contributor rules.

---

## Credits and license

The source code and tooling are licensed under the **GNU General Public License v3.0**. See [LICENSE](LICENSE).

### Legal notice and non-affiliation disclaimer

- **Prince of Persia** and **Prince of Persia: The Shadow and the Flame** are trademarks of Ubisoft Entertainment and Jordan Mechner.
- This is an unofficial, non-commercial fan preservation and compatibility project for educational, research and archival purposes. It is not affiliated with, endorsed by, sponsored by or supported by Ubisoft Entertainment or Jordan Mechner.
- The game's models, textures, audio, level data and binaries are not distributed with the port. You must supply your own legally acquired copy of the game.

### Dependencies and acknowledgments

- **Dynarmic**: ARMv7 dynamic recompiler by merryhime and contributors (0BSD)
- **Dear ImGui**: immediate-mode GUI by Omar Cornut and contributors (MIT)
- **SDL2**: window, audio and input (zlib)
- **OpenAL Soft**: 3D audio (LGPL v2+)
- **miniz**: ZIP extraction
- **stb_image**: image loading
- **pop2-vita**: PS Vita wrapper reference and research by usineur
