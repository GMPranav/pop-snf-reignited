#pragma once
/* Presenting a finished frame and holding the frame rate. */

#include <SDL2/SDL.h>
#include <stdint.h>

/* Swaps the window (resolving the offscreen framebuffer first), waiting for the compositor if that paces the game. */
void present_frame(SDL_Window *window);

/* QueryPerformanceCounter value right after the last swap (0 before the first one) */
int64_t present_last_swap_qpc(void);

/* Sleeps until the frame that began at frame_start_us has lasted long enough. Returns the microseconds slept.
 * Driver / DWM VSync already block for the display refresh, so the FPS limit only applies when VSync is off;
 * the software fallback paces at the display refresh rate. */
int64_t limit_frame_rate(int64_t frame_start_us);
