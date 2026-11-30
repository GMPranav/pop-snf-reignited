@echo off
setlocal
rem build.bat [--debug] [--clean] [--test] [--harness] [--apk <file.apk>]    (same options as build.ps1)

set "SCRIPT_DIR=%~dp0"
set "BUILD_DIR=%SCRIPT_DIR%build_app"
set DEBUG_FLAG=OFF
set BUILD_TYPE=Release
set HARNESS_FLAG=OFF
set CLEAN=
set RUN_TESTS=
set "APK="

:parse
if "%~1"=="" goto parsed
if /i "%~1"=="--debug" goto opt_debug
if /i "%~1"=="-debug" goto opt_debug
if /i "%~1"=="-d" goto opt_debug
if /i "%~1"=="--clean" (set CLEAN=1& shift& goto parse)
if /i "%~1"=="--test" (set RUN_TESTS=1& shift& goto parse)
if /i "%~1"=="--harness" (set HARNESS_FLAG=ON& shift& goto parse)
if /i "%~1"=="--apk" goto opt_apk
echo [BUILD] Unknown option: %~1
exit /b 1

:opt_debug
set DEBUG_FLAG=ON
set BUILD_TYPE=Debug
set HARNESS_FLAG=ON
shift
goto parse

:opt_apk
if not exist "%~f2" (
    echo [BUILD] APK not found: %~2
    exit /b 1
)
set "APK=%~f2"
shift
shift
goto parse

:parsed
rem Toolchain: tools\ (see setup.ps1), then the folder named by CPP_DEPS_DIR (an optional shared copy), then PATH
set "DEV_PATH="
call :add_tools "%SCRIPT_DIR%tools"
if defined CPP_DEPS_DIR call :add_tools "%CPP_DEPS_DIR%"
set "PATH=%DEV_PATH%%PATH%"

where cmake >nul 2>nul || goto no_tools
where g++ >nul 2>nul || goto no_tools

rem Ninja if there is one, otherwise the make that ships with w64devkit
set "GENERATOR=Ninja"
where ninja >nul 2>nul && goto have_generator
set "GENERATOR=MinGW Makefiles"
where mingw32-make >nul 2>nul || goto no_tools
:have_generator

rem A build folder made with another generator cannot be reused
if exist "%BUILD_DIR%\CMakeCache.txt" (
    findstr /x /c:"CMAKE_GENERATOR:INTERNAL=%GENERATOR%" "%BUILD_DIR%\CMakeCache.txt" >nul || set CLEAN=1
)
if defined CLEAN if exist "%BUILD_DIR%" (
    echo [BUILD] Cleaning build_app...
    rmdir /s /q "%BUILD_DIR%"
)

if "%DEBUG_FLAG%"=="ON" (
    echo [BUILD] Configuring in DEBUG mode
) else (
    echo [BUILD] Configuring in PRODUCTION mode ^(pass --debug for telemetry, logging and diagnostics^)
)
cmake -S "%SCRIPT_DIR%." -B "%BUILD_DIR%" -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -DENABLE_DEBUG=%DEBUG_FLAG% -DSNF_TEST_HARNESS=%HARNESS_FLAG%
if errorlevel 1 goto error
cmake --build "%BUILD_DIR%" --parallel
if errorlevel 1 goto error

echo.
echo [BUILD] Build successful! Executables deployed to game\

if defined RUN_TESTS (
    ctest --test-dir "%BUILD_DIR%" --output-on-failure
    if errorlevel 1 goto error
)

if not defined APK goto end
echo.
echo [BUILD] Extracting game assets from "%APK%"
rem The launcher is a windowed program: wait for it and show what it printed
start "" /wait "%SCRIPT_DIR%game\PoPSnF_Launcher.exe" --extract "%APK%" > "%BUILD_DIR%\extract.log" 2>&1
set EXTRACT_RESULT=%errorlevel%
type "%BUILD_DIR%\extract.log"
if not "%EXTRACT_RESULT%"=="0" exit /b %EXTRACT_RESULT%
echo [BUILD] Ready. Run game\PoPSnF_Launcher.exe
goto end

:no_tools
echo [BUILD] The toolchain ^(cmake, g++, ninja or mingw32-make^) was not found. Run setup.ps1 to download it.
exit /b 1

:error
set BUILD_RESULT=%errorlevel%
echo.
echo [BUILD] Build failed with error %BUILD_RESULT%
exit /b %BUILD_RESULT%

:end
exit /b 0

:add_tools
if exist "%~1\w64devkit\bin" set "DEV_PATH=%DEV_PATH%%~1\w64devkit\bin;"
if exist "%~1\cmake\bin" set "DEV_PATH=%DEV_PATH%%~1\cmake\bin;"
if exist "%~1\ninja" set "DEV_PATH=%DEV_PATH%%~1\ninja;"
exit /b 0
