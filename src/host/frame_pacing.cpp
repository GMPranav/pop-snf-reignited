#include "frame_pacing.h"
#include "perf_profiler.h"
#include "video.h"
#include "win32_platform.h"
#include "config.h"
#include "bridge/bridge_gles.h"

#include <GL/gl.h>
#include <immintrin.h> /* _mm_pause() */

static int64_t s_last_swap_qpc = 0;

int64_t present_last_swap_qpc(void) { return s_last_swap_qpc; }

void present_frame(SDL_Window *window) {
    // Submit the frame's rendering. (glFinish would also wait for the previous frame's present to be
    // consumed by the compositor, costing a whole extra refresh interval on hybrid GPUs.)
    if (g_video.offscreen) glFlush();
    int64_t t0 = perf_now_us();
    // With the driver swap interval at 0, wait for the compositor's vblank BEFORE presenting so
    // the swap lands right after a refresh instead of mid-scanout.
    if (g_video.pacing == PACING_DWM) {
        dwm_flush();
        // Optional extra wait so the present copy lands clear of the compositor's own pass
        if (g_config.present_delay_ms > 0.0f) {
            int64_t start = perf_now_us();
            int64_t delay_us = (int64_t)(g_config.present_delay_ms * 1000.0f);
            int64_t coarse_ms = (delay_us - 1500) / 1000;
            if (coarse_ms > 0) SDL_Delay((Uint32)coarse_ms);
            while (perf_now_us() - start < delay_us) _mm_pause();
        }
    }
    int64_t t1 = perf_now_us();
    if (g_video.offscreen) bridge_gles_present(g_video.window_w, g_video.window_h);
    int64_t t2 = perf_now_us();
    SDL_GL_SwapWindow(window);
    perf_set_present_phases(t1 - t0, t2 - t1, perf_now_us() - t2);

    LARGE_INTEGER qpc;
    QueryPerformanceCounter(&qpc);
    s_last_swap_qpc = qpc.QuadPart;
}

int64_t limit_frame_rate(int64_t frame_start_us) {
    int64_t target_us = 0;
    if (g_video.pacing == PACING_OFF) {
        target_us = (g_config.fps_limit > 0) ? (1000000LL / g_config.fps_limit) : 0;
    } else if (g_video.pacing == PACING_SOFTWARE) {
        target_us = 1000000LL / (g_video.display_hz > 0 ? g_video.display_hz : 60);
    }

    int64_t elapsed_us = perf_now_us() - frame_start_us;
    if (target_us <= 0 || elapsed_us >= target_us) return 0;

    int64_t sleep_start = perf_now_us();
    /* Hybrid sleep: coarse SDL_Delay for the bulk (leave 1.5ms spin margin), then busy-wait for the final window.
     * With timeBeginPeriod(1) active, SDL_Delay wakes within ~1ms so a 1.5ms margin is comfortably safe.
     * This gives sub-millisecond frame precision without burning a full CPU core. */
    int64_t delay_ms = (target_us - elapsed_us - 1500) / 1000;
    if (delay_ms > 0) {
        SDL_Delay((Uint32)delay_ms);
    }
    while (perf_now_us() - frame_start_us < target_us) {
        _mm_pause(); /* hint to CPU: we're spinning, reduce power/heat */
    }
    return perf_now_us() - sleep_start;
}
