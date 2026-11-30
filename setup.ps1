<#
.SYNOPSIS
    Downloads the portable build toolchain into tools\: w64devkit (GCC), CMake and Ninja.
.DESCRIPTION
    Each download is checked against the SHA-256 recorded below before it is unpacked. Tools that are already in the
    tools folder are left alone. Nothing is installed system-wide and PATH is not changed; build.ps1 and build.bat find
    the tools by themselves. Needs Windows 10 or later and an internet connection (about 120 MB).
.PARAMETER ToolsDir
    Where to put the tools (default: tools\ next to this script).
.EXAMPLE
    .\setup.ps1
#>
param(
    [string]$ToolsDir
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Windows PowerShell downloads are very slow with the progress bar
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

if (-not $ToolsDir) { $ToolsDir = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "tools" }

# The pinned versions. To update one, take the new SHA-256 from the release's published checksums.
$packages = @(
    @{
        Name    = "w64devkit 2.9.1 (GCC 16.2.0)"
        Folder  = "w64devkit"
        Check   = "bin\g++.exe"
        File    = "w64devkit-x64-2.9.1.7z.exe"
        Url     = "https://github.com/skeeto/w64devkit/releases/download/v2.9.1/w64devkit-x64-2.9.1.7z.exe"
        Sha256  = "9208c19755cd4964b7915b9afcf02c66d493a4c870c4b3e83f6c538d9c1237a5"
        Kind    = "sfx"
    },
    @{
        Name    = "CMake 4.4.3"
        Folder  = "cmake"
        Check   = "bin\cmake.exe"
        File    = "cmake-4.4.3-windows-x86_64.zip"
        Url     = "https://github.com/Kitware/CMake/releases/download/v4.4.3/cmake-4.4.3-windows-x86_64.zip"
        Sha256  = "4d52ebab7193a698651639ed80d8d04fd903358843572cf44c7fd234cb7c26ab"
        Kind    = "zip-with-root"
    },
    @{
        Name    = "Ninja 1.13.2"
        Folder  = "ninja"
        Check   = "ninja.exe"
        File    = "ninja-win.zip"
        Url     = "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip"
        Sha256  = "07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65"
        Kind    = "zip"
    }
)

New-Item -ItemType Directory -Force $ToolsDir | Out-Null
$downloads = Join-Path $ToolsDir ".downloads"

foreach ($package in $packages) {
    $target = Join-Path $ToolsDir $package.Folder
    if (Test-Path (Join-Path $target $package.Check)) {
        Write-Host "[SETUP] $($package.Name): already present" -ForegroundColor DarkGray
        continue
    }

    New-Item -ItemType Directory -Force $downloads | Out-Null
    $archive = Join-Path $downloads $package.File
    if (-not (Test-Path $archive) -or (Get-FileHash $archive -Algorithm SHA256).Hash -ne $package.Sha256) {
        Write-Host "[SETUP] $($package.Name): downloading $($package.Url)" -ForegroundColor Cyan
        Invoke-WebRequest -Uri $package.Url -OutFile $archive -UseBasicParsing
    }

    $actual = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $package.Sha256) {
        Remove-Item -LiteralPath $archive -Force
        throw "$($package.Name): checksum mismatch (expected $($package.Sha256), got $actual). The download was deleted."
    }

    Write-Host "[SETUP] $($package.Name): unpacking" -ForegroundColor Cyan
    # Unpack beside the target first, so an interrupted run never leaves a half-filled tool folder
    $staging = Join-Path $downloads ("unpack-" + $package.Folder)
    if (Test-Path $staging) { Remove-Item -LiteralPath $staging -Recurse -Force }
    New-Item -ItemType Directory -Force $staging | Out-Null

    switch ($package.Kind) {
        "sfx" {
            $process = Start-Process -FilePath $archive -ArgumentList @("-y", "-o`"$staging`"") -Wait -PassThru -WindowStyle Hidden
            if ($process.ExitCode -ne 0) { throw "$($package.Name): self-extractor failed with exit code $($process.ExitCode)" }
            $content = Join-Path $staging $package.Folder
        }
        "zip-with-root" {
            Expand-Archive -LiteralPath $archive -DestinationPath $staging -Force
            $content = (Get-ChildItem -LiteralPath $staging -Directory | Select-Object -First 1).FullName
        }
        "zip" {
            Expand-Archive -LiteralPath $archive -DestinationPath $staging -Force
            $content = $staging
        }
    }
    if (-not (Test-Path (Join-Path $content $package.Check))) {
        throw "$($package.Name): $($package.Check) not found in the archive"
    }
    if (Test-Path $target) { Remove-Item -LiteralPath $target -Recurse -Force }
    Move-Item -LiteralPath $content -Destination $target
    if (Test-Path $staging) { Remove-Item -LiteralPath $staging -Recurse -Force }
    Remove-Item -LiteralPath $archive -Force
}

if ((Test-Path $downloads) -and -not (Get-ChildItem -LiteralPath $downloads)) { Remove-Item -LiteralPath $downloads -Force }
Write-Host "`n[SETUP] Toolchain ready in $ToolsDir. Next: .\build.ps1" -ForegroundColor Green
