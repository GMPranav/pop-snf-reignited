#include "win32_platform.h"
#include "log.h"
#include "common/win32_display_tweaks.h"

#include <stdio.h>
#include <string.h>

namespace {
typedef HRESULT (WINAPI *PFN_DwmFlush)(void);
typedef HRESULT (WINAPI *PFN_DwmGetCompositionTimingInfo)(HWND hwnd, DWM_TIMING_INFO *info);
PFN_DwmFlush s_flush = nullptr;
PFN_DwmGetCompositionTimingInfo s_timing = nullptr;
bool s_queried = false;
bool s_composition_enforced = false;
}

void platform_use_exe_dir_as_cwd(void) {
    char exe_dir[MAX_PATH];
    if (GetModuleFileNameA(NULL, exe_dir, MAX_PATH)) {
        char *last_slash = strrchr(exe_dir, '\\');
        if (!last_slash) last_slash = strrchr(exe_dir, '/');
        if (last_slash) {
            *last_slash = '\0';
            SetCurrentDirectoryA(exe_dir);
        }
    }
}

void platform_attach_console(void) {
    if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
}

void platform_apply_display_settings(int gpu_preference) {
    char exe_path[MAX_PATH];
    if (!GetModuleFileNameA(NULL, exe_path, MAX_PATH)) return;
    s_composition_enforced = ensure_compatibility_flags(exe_path, g_debug_mode);
    apply_windows_gpu_preference(exe_path, gpu_preference);
}

void dwm_init(void) {
    if (s_queried) return;
    s_queried = true;
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    if (!dwm) return;
    s_flush = (PFN_DwmFlush)(void*)GetProcAddress(dwm, "DwmFlush");
    s_timing = (PFN_DwmGetCompositionTimingInfo)(void*)GetProcAddress(dwm, "DwmGetCompositionTimingInfo");
    if (s_flush && g_debug_mode) {
        printf("[+] DwmFlush compositor synchronization loaded from dwmapi.dll\n");
    }
    if (s_timing && g_debug_mode) {
        printf("[+] DwmGetCompositionTimingInfo timing diagnostics loaded from dwmapi.dll\n");
    }
}

bool dwm_flush_available(void) { return s_flush != nullptr; }

void dwm_flush(void) {
    if (s_flush) s_flush();
}

bool dwm_timing(DWM_TIMING_INFO *timing) {
    if (!s_timing || !timing) return false;
    timing->cbSize = sizeof(*timing);
    return SUCCEEDED(s_timing(NULL, timing));
}

bool dwm_composition_enforced(void) { return s_composition_enforced; }
