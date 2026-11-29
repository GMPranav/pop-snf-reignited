@echo off
setlocal

set SCRIPT_DIR=%~dp0
rem C++ toolchain (w64devkit = gcc, cmake): the project's own tools\, then the shared folder named by CPP_DEPS_DIR, then PATH.
set DEV_PATH=
if exist "%SCRIPT_DIR%tools\w64devkit\bin" set DEV_PATH=%DEV_PATH%%SCRIPT_DIR%tools\w64devkit\bin;
if exist "%SCRIPT_DIR%tools\cmake\bin" set DEV_PATH=%DEV_PATH%%SCRIPT_DIR%tools\cmake\bin;
if defined CPP_DEPS_DIR if exist "%CPP_DEPS_DIR%\w64devkit\bin" set DEV_PATH=%DEV_PATH%%CPP_DEPS_DIR%\w64devkit\bin;
if defined CPP_DEPS_DIR if exist "%CPP_DEPS_DIR%\cmake\bin" set DEV_PATH=%DEV_PATH%%CPP_DEPS_DIR%\cmake\bin;
set PATH=%DEV_PATH%%PATH%

set DEBUG_FLAG=OFF
set BUILD_TYPE=Release

if "%~1"=="--debug" goto set_debug
if "%~1"=="-debug" goto set_debug
if "%~1"=="-d" goto set_debug

echo [BUILD] Configuring in PRODUCTION mode (lean, silent, high-performance)
echo [BUILD] Pass '--debug' to build with telemetry, logging, and diagnostics enabled.
goto run_cmake

:set_debug
set DEBUG_FLAG=ON
set BUILD_TYPE=Debug
echo [BUILD] Configuring in DEBUG mode (--debug enabled)

:run_cmake
cmake -B build_app -G Ninja -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -DENABLE_DEBUG=%DEBUG_FLAG%
if errorlevel 1 goto error

cmake --build build_app
if errorlevel 1 goto error

echo.
echo [BUILD] Build successful! Game executables deployed to game/
goto end

:error
echo.
echo [BUILD] Build failed with error %errorlevel%
exit /b %errorlevel%

:end
