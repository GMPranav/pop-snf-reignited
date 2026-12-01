cmake_minimum_required(VERSION 3.20)
project(PoPSnF_Reignited LANGUAGES C CXX RC)

# The port targets one platform: 64-bit Windows built with MinGW-w64 GCC. The vendored libdynarmic.a is a MinGW
# static C++ library (not usable with MSVC), and the host code uses Win32 directly.
if(NOT (WIN32 AND MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 8))
    message(FATAL_ERROR "PoP: SnF Reignited builds only for 64-bit Windows with MinGW-w64 GCC (see SETUP.md).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wno-unused-parameter)

# Build mode: production (default) or debug
option(ENABLE_DEBUG "Enable debug logging, telemetry, profiling, and diagnostics" OFF)
if(ENABLE_DEBUG OR CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(SNF_IS_DEBUG ON)
else()
    set(SNF_IS_DEBUG OFF)
endif()
option(SNF_TEST_HARNESS "Compile the scripted regression-test options (--menu, --action, --frames) into the game" ${SNF_IS_DEBUG})

add_compile_definitions(SNF_DEBUG=$<BOOL:${SNF_IS_DEBUG}>)
message(STATUS "SnF build mode: debug=${SNF_IS_DEBUG} test-harness=${SNF_TEST_HARNESS}")

set(SNF_SDL2_DIR "${CMAKE_SOURCE_DIR}/third_party/SDL2/x86_64-w64-mingw32")
set(SNF_SDL2_LIB "${SNF_SDL2_DIR}/lib/libSDL2.dll.a")
set(SNF_SDL2_DLL "${SNF_SDL2_DIR}/bin/SDL2.dll")
set(SNF_OPENAL_LIB "${CMAKE_SOURCE_DIR}/third_party/openal/libs/Win64/libOpenAL32.dll.a")
set(SNF_OPENAL_DLL "${CMAKE_SOURCE_DIR}/third_party/openal/bin/Win64/soft_oal.dll")
set(SNF_DYNARMIC_LIB "${CMAKE_SOURCE_DIR}/third_party/dynarmic/lib/windows-x64/libdynarmic.a")

include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/third_party/dynarmic/include
    ${SNF_SDL2_DIR}/include
    ${SNF_SDL2_DIR}/include/SDL2
    ${CMAKE_SOURCE_DIR}/third_party/openal/include
    ${CMAKE_SOURCE_DIR}/third_party/imgui
    ${CMAKE_SOURCE_DIR}/third_party/imgui/backends
    ${CMAKE_SOURCE_DIR}/third_party/stb
    ${CMAKE_SOURCE_DIR}/third_party/miniz
)

# --- Libraries ------------------------------------------------------------------------------------------------------
# Shared by the game and the launcher
add_library(snf_common STATIC
    src/common/bmp_writer.c
    src/common/languages.c
    src/common/resources.c
    src/common/sha256.c
    src/common/win32_display_tweaks.cpp
    src/config.cpp
    src/gpu_detect.cpp
)
target_link_libraries(snf_common PUBLIC ${SNF_SDL2_LIB} bcrypt advapi32)

# Guest side: ELF loading, binary patching, the guest heap and Android's file system conventions
add_library(snf_guest STATIC
    src/bridge/android_fs.c
    src/elf32/elf32_loader.c
    src/engine/guest_patch.cpp
    src/bridge/guest_context.c
    src/bridge/guest_heap.c
)

# Pure data transforms used by the GLES bridge
add_library(snf_gles_codecs STATIC
    src/bridge/gles/etc1_decode.c
    src/bridge/gles/shader_translate.c
)

# Third-party sources are built as shipped; silence their known warnings
set_source_files_properties(third_party/miniz/miniz.c PROPERTIES COMPILE_OPTIONS -Wno-type-limits)

# --- Resources ------------------------------------------------------------------------------------------------------
# windres is run from src/res with relative paths, which also copes with spaces in the project path
function(snf_resource out_var script)
    set(object "${CMAKE_CURRENT_BINARY_DIR}/${script}.res.obj")
    set(depends "${CMAKE_SOURCE_DIR}/src/res/${script}.rc" "${CMAKE_SOURCE_DIR}/src/res/resource_ids.h"
                "${CMAKE_SOURCE_DIR}/src/res/app.manifest" "${CMAKE_SOURCE_DIR}/src/res/app_icon.ico" ${ARGN})
    add_custom_command(
        OUTPUT "${object}"
        COMMAND "${CMAKE_RC_COMPILER}" -i "${script}.rc" -o "${object}"
        DEPENDS ${depends}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/src/res"
        VERBATIM
    )
    set(${out_var} "${object}" PARENT_SCOPE)
endfunction()

snf_resource(SNF_GAME_RES app "${CMAKE_SOURCE_DIR}/assets/reignited_logo.dxt5")
snf_resource(SNF_LAUNCHER_RES launcher
    "${CMAKE_SOURCE_DIR}/assets/launcher/hero.jpg"
    "${CMAKE_SOURCE_DIR}/assets/launcher/logo.png"
    "${CMAKE_SOURCE_DIR}/src/res/app_icon.png")

# --- Game -----------------------------------------------------------------------------------------------------------
add_executable(PoPSnF_Reignited
    src/main.cpp
    src/host/engine_api.cpp
    src/host/engine_patches.cpp
    src/host/engine_state.cpp
    src/host/frame_pacing.cpp
    src/host/input_bindings.cpp
    src/host/input_mapper.cpp
    src/host/log_tee.cpp
    src/host/perf_profiler.cpp
    src/host/screenshots.cpp
    src/host/startup_splash.cpp
    src/host/video.cpp
    src/host/watchdog.cpp
    src/host/win32_platform.cpp
    src/runtime/dynarmic_host.cpp
    src/mods/potion_counter.cpp
    src/mods/soft_mods.cpp
    src/mods/soft_mod_patches.cpp
    src/bridge/bridge_gles.c
    src/bridge/gles/gles_procs.c
    src/bridge/gles/offscreen_fbo.c
    src/bridge/gles/screenshot.c
    src/bridge/bridge_jni.c
    src/bridge/bridge_libc.c
    src/bridge/libc_comparators.c
    src/bridge/libc_fs.c
    src/bridge/libc_printf_math.c
    src/bridge/libc_string.c
    src/bridge/vfs_stk.c
    src/bridge/bridge_openal.c
    ${SNF_GAME_RES}
)
if(SNF_TEST_HARNESS)
    target_sources(PoPSnF_Reignited PRIVATE src/debug/test_harness.cpp)
endif()
target_compile_definitions(PoPSnF_Reignited PRIVATE SNF_TEST_HARNESS=$<BOOL:${SNF_TEST_HARNESS}>)
target_link_libraries(PoPSnF_Reignited PRIVATE
    ${SNF_DYNARMIC_LIB}
    # snf_guest and the bridges reference each other's symbols
    snf_guest snf_gles_codecs snf_common
    ${SNF_OPENAL_LIB}
    opengl32 winmm
)

# --- Launcher -------------------------------------------------------------------------------------------------------
add_executable(PoPSnF_Launcher
    src/launcher/launcher_main.cpp
    src/launcher/key_binding.cpp
    src/launcher/launcher_system.cpp
    src/launcher/launcher_theme.cpp
    src/launcher/launcher_views.cpp
    src/launcher/extractor.cpp
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_sdl2.cpp
    third_party/imgui/backends/imgui_impl_opengl2.cpp
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
    ${SNF_LAUNCHER_RES}
)
target_link_libraries(PoPSnF_Launcher PRIVATE snf_common opengl32 winmm comdlg32 gdi32)

# Production builds target the Windows GUI subsystem (no console window) and strip symbols
if(NOT SNF_IS_DEBUG)
    set_target_properties(PoPSnF_Reignited PoPSnF_Launcher PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(PoPSnF_Reignited PRIVATE -s)
    target_link_options(PoPSnF_Launcher PRIVATE -s)
endif()

# --- Deployment -----------------------------------------------------------------------------------------------------
# Both executables and their DLLs go next to each other in the build folder and in game/
function(snf_deploy target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/game"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${target}>" "${CMAKE_SOURCE_DIR}/game/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNF_SDL2_DLL}" "$<TARGET_FILE_DIR:${target}>/SDL2.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNF_SDL2_DLL}" "${CMAKE_SOURCE_DIR}/game/SDL2.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNF_OPENAL_DLL}" "$<TARGET_FILE_DIR:${target}>/OpenAL32.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNF_OPENAL_DLL}" "${CMAKE_SOURCE_DIR}/game/OpenAL32.dll"
        VERBATIM
    )
endfunction()
snf_deploy(PoPSnF_Reignited)
snf_deploy(PoPSnF_Launcher)

# --- Tests ----------------------------------------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
