#pragma once
/* Windows specifics of the game host: working directory, console, display settings and the desktop compositor. */

#include <windows.h>
#include <dwmapi.h>

/* Locks the working directory to the folder of the executable. */
void platform_use_exe_dir_as_cwd(void);

/* Debug runs: attaches to the parent console (or opens one) for stdout/stderr. */
void platform_attach_console(void);

/* Applies the compatibility flag and graphics preference of this executable. */
void platform_apply_display_settings(int gpu_preference);

/* Desktop Window Manager entry points, resolved at runtime. */
void dwm_init(void);
bool dwm_flush_available(void);
void dwm_flush(void);
bool dwm_timing(DWM_TIMING_INFO *timing);   /* false if unavailable or the query failed */
bool dwm_composition_enforced(void);        /* the compatibility flag is in place */
