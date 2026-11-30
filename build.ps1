<#
.SYNOPSIS
    Builds PoPSnF_Reignited.exe and PoPSnF_Launcher.exe and deploys them into game\.
.PARAMETER debug
    Debug build: console, logging, telemetry and the scripted test options.
.PARAMETER clean
    Delete build_app\ first.
.PARAMETER test
    Run the unit tests after building.
.PARAMETER harness
    Compile the scripted test options (--menu, --action, --frames) into a release build.
.PARAMETER apk
    After building, extract the game assets from this APK into game\.
.EXAMPLE
    .\build.ps1 -apk "C:\Games\PrinceOfPersia.apk"
#>
param(
    [switch]$debug,
    [switch]$clean,
    [switch]$test,
    [switch]$harness,
    [string]$apk
)

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $scriptDir "build_app"

# "--debug" / "--clean" / "--test" (the build.bat spelling) arrive as the first positional argument
foreach ($word in @($apk) + $args) {
    switch ($word) {
        "--debug"   { $debug = $true }
        "--clean"   { $clean = $true }
        "--test"    { $test = $true }
        "--harness" { $harness = $true }
    }
}
if ($apk -like "--*") { $apk = "" }

# Check the APK argument before spending time on a build
if ($apk) {
    if (-not (Test-Path -LiteralPath $apk -PathType Leaf)) {
        Write-Host "[BUILD] APK not found: $apk" -ForegroundColor Red
        exit 1
    }
    $apk = (Resolve-Path -LiteralPath $apk).ProviderPath
}

# Toolchain: tools\ (see setup.ps1), then the folder named by CPP_DEPS_DIR (an optional shared copy), then PATH
$toolDirs = @()
foreach ($toolRoot in @("$scriptDir\tools", $env:CPP_DEPS_DIR)) {
    if (-not $toolRoot) { continue }
    foreach ($sub in "w64devkit\bin", "cmake\bin", "ninja") {
        if (Test-Path "$toolRoot\$sub") { $toolDirs += "$toolRoot\$sub" }
    }
}
if ($toolDirs.Count -gt 0) { $env:PATH = ($toolDirs -join ';') + ';' + $env:PATH }

foreach ($tool in "cmake", "g++") {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Host "[BUILD] '$tool' was not found. Run .\setup.ps1 to download the toolchain." -ForegroundColor Red
        exit 1
    }
}

# Ninja if there is one, otherwise the make that ships with w64devkit
if (Get-Command ninja -ErrorAction SilentlyContinue) {
    $generator = "Ninja"
} elseif (Get-Command mingw32-make -ErrorAction SilentlyContinue) {
    $generator = "MinGW Makefiles"
} else {
    Write-Host "[BUILD] Neither ninja nor mingw32-make was found. Run .\setup.ps1." -ForegroundColor Red
    exit 1
}

$debugFlag = "OFF"
$buildType = "Release"
if ($debug) {
    $debugFlag = "ON"
    $buildType = "Debug"
    Write-Host "[BUILD] Configuring in DEBUG mode" -ForegroundColor Cyan
} else {
    Write-Host "[BUILD] Configuring in PRODUCTION mode (pass -debug for telemetry, logging and diagnostics)" -ForegroundColor Green
}
$harnessFlag = if ($harness -or $debugFlag -eq "ON") { "ON" } else { "OFF" }

# A build folder made with another generator cannot be reused
$cache = Join-Path $buildDir "CMakeCache.txt"
if (Test-Path $cache) {
    $cached = Select-String -Path $cache -Pattern "^CMAKE_GENERATOR:INTERNAL=(.*)$" | Select-Object -First 1
    if ($cached -and $cached.Matches[0].Groups[1].Value -ne $generator) { $clean = $true }
}
if ($clean -and (Test-Path $buildDir)) {
    Write-Host "[BUILD] Cleaning build_app..." -ForegroundColor Yellow
    Remove-Item -Recurse -Force $buildDir
}

cmake -S "$scriptDir" -B "$buildDir" -G "$generator" "-DCMAKE_BUILD_TYPE=$buildType" "-DENABLE_DEBUG=$debugFlag" "-DSNF_TEST_HARNESS=$harnessFlag"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build "$buildDir" --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`n[BUILD] Build successful! Executables deployed to game\" -ForegroundColor Green

if ($test) {
    ctest --test-dir "$buildDir" --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($apk) {
    Write-Host "`n[BUILD] Extracting game assets from $apk" -ForegroundColor Cyan
    $log = Join-Path $buildDir "extract.log"
    # The launcher is a windowed program: wait for it and show what it printed
    $process = Start-Process -FilePath "$scriptDir\game\PoPSnF_Launcher.exe" -ArgumentList @("--extract", "`"$apk`"") `
        -Wait -PassThru -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    Get-Content $log, "$log.err" -Encoding UTF8
    if ($process.ExitCode -ne 0) { exit $process.ExitCode }
    Write-Host "`n[BUILD] Ready. Run .\game\PoPSnF_Launcher.exe" -ForegroundColor Green
}
