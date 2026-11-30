# Setting up from a fresh clone

You need 64-bit Windows 10 or 11, PowerShell, and a legally obtained Android `.apk` of Prince of Persia: The Shadow and the Flame. The repository holds the source, the build scripts and the prebuilt libraries it links against; the toolchain, the game files and the build output are created locally.

## 1. Clone

```powershell
git clone <repo-url> "SnF PC Port"
```

```powershell
cd "SnF PC Port"
```

## 2. Get the toolchain

```powershell
.\setup.ps1
```

This downloads into `tools\`, verifying each archive against the SHA-256 recorded in the script:

| Tool | Version |
| :--- | :--- |
| w64devkit (MinGW-w64 GCC) | 2.9.1 (GCC 16.2.0) |
| CMake | 4.4.3 |
| Ninja | 1.13.2 |

Nothing is installed system-wide. If PowerShell refuses to run scripts, see `Get-Help about_Execution_Policies`.

To use your own copies instead, put `cmake`, `g++` and `ninja` (or only `mingw32-make`) on `PATH`. The build scripts look in `tools\` first, then in the folder named by the optional `CPP_DEPS_DIR` environment variable (same layout as `tools\`), then on `PATH`. Without Ninja they use the `MinGW Makefiles` generator.

The prebuilt `libdynarmic.a` is a MinGW GCC C++ library, so MSVC cannot build this project.

## 3. Build

```powershell
.\build.ps1
```

| Option (`build.ps1`) | `build.bat` | Effect |
| :--- | :--- | :--- |
| `-debug` | `--debug` | Debug build: logging, telemetry, scripted test options |
| `-clean` | `--clean` | Delete `build_app\` first |
| `-test` | `--test` | Run the unit tests afterwards |
| `-harness` | `--harness` | Add the scripted test options to a release build |
| `-apk <file>` | `--apk <file>` | Extract the game assets from your APK into `game\` |

Both executables, `SDL2.dll` and `OpenAL32.dll` are copied to `game\`.

Manual CMake, if you prefer:

```powershell
$env:PATH = "$PWD\tools\w64devkit\bin;$PWD\tools\cmake\bin;$PWD\tools\ninja;" + $env:PATH
```

```powershell
cmake -B build_app -G Ninja -DCMAKE_BUILD_TYPE=Release
```

```powershell
cmake --build build_app
```

```powershell
ctest --test-dir build_app --output-on-failure
```

## 4. Provide the game files

Any one of:

- In the launcher: **Extract Game Assets**, then pick your `.apk`.
- As part of the build: `.\build.ps1 -apk "C:\path\to\your.apk"`.
- From the command line: `.\game\PoPSnF_Launcher.exe --extract "C:\path\to\your.apk"`.

Extraction writes into the launcher's folder:

| File | From the APK | Required |
| :--- | :--- | :--- |
| `libS3DClient.so` | `lib/armeabi-v7a/libS3DClient.so` | yes |
| `S3DMain.stk` | `assets/S3DMain.smf` | yes |
| `app_splash.png` | `res/drawable*/app_splash.png` | no (startup splash only) |

The game reads all of its assets from `S3DMain.stk`; no loose asset folders are needed. Folders and file names may contain non-English characters.

### Supported version

Exactly one build of `libS3DClient.so` is supported, because the port patches it and reads its internal structures at fixed offsets:

```
size    10678148 bytes
SHA-256 8161a1701bb6d4fd596421b00756e6c6b1781d6025b773ee4a2d06d8f1bd606e
```

An APK with a different library is rejected before anything is written. If you want to experiment anyway, pass `--allow-unknown-engine` to both the launcher (`--extract`) and the game. Every patch still checks the original instructions and stops the game if they differ.

## 5. Run

```powershell
.\game\PoPSnF_Launcher.exe
```

or start the game directly:

```powershell
.\game\PoPSnF_Reignited.exe
```

---

## What is not in the repository

| Excluded | Reason |
| :--- | :--- |
| `game/` | Build output and Ubisoft's game files |
| `ref_assets/`, `*.apk` | Copyrighted platform dumps |
| `tools/` binaries | Downloaded by `setup.ps1` (the utility scripts in `tools/` are tracked) |
| `build_app/` | CMake build directory |
| `screenshots/`, `*.log`, `*.xkv` | Generated output |

---

## Appendix: rebuilding the vendored Dynarmic library

Boost and the Dynarmic sources are not vendored. To regenerate `third_party/dynarmic/lib/windows-x64/libdynarmic.a`:

1. Get the sources, and the Boost 1.84.0 headers in `temp_boost`:

   ```powershell
   git clone --recursive https://github.com/merryhime/dynarmic.git temp_dynarmic
   ```

2. Configure and build the ARM32-only target:

   ```powershell
   cmake -S temp_dynarmic -B build_dynarmic -G Ninja -DCMAKE_BUILD_TYPE=Release `
     "-DBOOST_ROOT=$PWD/temp_boost" `
     "-DBoost_INCLUDE_DIR=$PWD/temp_boost" `
     "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
     -DDYNARMIC_TESTS=OFF -DDYNARMIC_TARGET_ARM64=OFF -DDYNARMIC_ENABLE_DISASSEMBLER=OFF -DBUILD_SHARED_LIBS=OFF
   ```

   ```powershell
   cmake --build build_dynarmic --config Release
   ```

3. Merge the static libraries into one:

   ```powershell
   New-Item -ItemType Directory -Force -Path third_party/dynarmic/lib/windows-x64 | Out-Null

   @"
   CREATE third_party/dynarmic/lib/windows-x64/libdynarmic.a
   ADDLIB build_dynarmic/src/dynarmic/libdynarmic.a
   ADDLIB build_dynarmic/externals/fmt/libfmt.a
   ADDLIB build_dynarmic/externals/mcl/src/libmcl.a
   ADDLIB build_dynarmic/externals/zydis/libZydis.a
   ADDLIB build_dynarmic/externals/zydis/zycore/libZycore.a
   SAVE
   END
   "@ | Set-Content combine.mri -Encoding Ascii

   cmd /c "ar -M < combine.mri"
   Remove-Item combine.mri
   ```

4. Copy the public headers, then delete the temporary folders:

   ```powershell
   New-Item -ItemType Directory -Force -Path third_party/dynarmic/include/dynarmic | Out-Null
   foreach ($d in "interface", "common", "frontend", "ir") {
       Copy-Item -Recurse -Force "temp_dynarmic/src/dynarmic/$d" third_party/dynarmic/include/dynarmic/
   }
   Copy-Item -Recurse -Force temp_dynarmic/externals/mcl/include/mcl third_party/dynarmic/include/
   Get-ChildItem -Path third_party/dynarmic/include -Recurse -Filter *.cpp | Remove-Item -Force
   Remove-Item -Recurse -Force temp_dynarmic, temp_boost, build_dynarmic
   ```
