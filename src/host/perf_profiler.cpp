#include "perf_profiler.h"
#include "log.h"
#include "video.h"
#include "win32_platform.h"
#include "build_version.h"
#include "config.h"
#include "bridge/bridge_libc.h"
#include "runtime/dynarmic_host.h"
#include "mods/soft_mods.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <direct.h>
#include <windows.h>

/* =========================================================================
 * Per-frame Performance Profiler
 * =========================================================================
 * Tracks three phases each frame:
 *   ENGINE  - dynarmic_call(engineRunOneFrame) + all per-frame bridge work
 *   SWAP    - SDL_GL_SwapWindow (blocks until VSync if vsync=on)
 *   SLEEP   - SDL_Delay used for the 60fps cap
 *
 * Every 60 frames (≈1 s) a summary line is written to stdout and perf.log:
 *   [PERF] frame=N  fps=60.0  avg=16.7ms  p50=16.6  p95=17.2  p99=18.1  max=22.4
 *          engine=15.8ms  swap=0.7ms  sleep=0.2ms  jitter=0  heap_delta=+0MB
 *
 * Any frame whose TOTAL exceeds JITTER_THRESHOLD_US gets an immediate line:
 *   [JITTER f=N] total=24.3ms  engine=23.1ms  swap=1.1ms  sleep=0.0ms
 *                heap_delta=+4MB  (asset load spike?)
 * ========================================================================= */
#define PERF_WINDOW   300            /* sliding window size (frames) */
#define JITTER_US     20000          /* 20 ms - anything over this is a jitter (unpaced mode) */
#define PERF_REPORT_INTERVAL 60      /* print summary every N frames */

struct FrameTimings {
    int64_t total_us;
    int64_t engine_us;
    int64_t swap_us;       /* whole presentation phase: dwm + present + swap call + everything between */
    int64_t sleep_us;
    int64_t heap_delta_allocs;  /* net allocation count (mallocs - frees) this frame */
    int64_t dwm_us;        /* waiting for the compositor refresh */
    int64_t present_us;    /* offscreen resolve + blit to the window (stalls here when the GPU is behind) */
    int64_t swapcall_us;   /* SDL_GL_SwapWindow */
};

static FrameTimings  s_perf_window[PERF_WINDOW];
static int           s_perf_head   = 0;
static int           s_perf_filled = 0;

static FILE         *s_perf_log    = nullptr;
static int64_t       s_perf_qpf    = 1;   /* QueryPerformanceFrequency */
static int64_t       s_frame_jitter_total = 0;  /* jitter count this second */

/* Cumulative heap counters snapped at frame start */
static uint64_t s_perf_malloc_prev = 0;
static uint64_t s_perf_free_prev   = 0;

/* Presentation-path phase timings of the current frame (filled in by the swap code in the main loop) */
static int64_t s_ph_dwm_us = 0, s_ph_present_us = 0, s_ph_swapcall_us = 0;

/* Run-wide state for the performance log (enabled by --debug or PerfLog = 1 in config.ini) */
static bool     s_perf_enabled     = false;
static int64_t  s_perf_start_us    = 0;
static uint64_t s_run_frames       = 0;
static uint64_t s_run_over_budget  = 0;   /* frames longer than one refresh + 4 ms */
static uint64_t s_run_missed_vsync = 0;   /* frames longer than 1.5 refreshes (a visibly repeated frame) */
static int64_t  s_run_max_total_us = 0;
static int64_t  s_run_sum_total_us = 0;
static int64_t  s_sec_over = 0, s_sec_missed = 0;
static uint32_t s_perf_scene = 0, s_perf_ce_state = 0;   /* current scene / engine state, set by the main loop */
static uint32_t s_perf_last_scene = 0;
static int      s_spike_lines_sec = 0;   /* spike lines written this second (capped) */
/* Host-call profile (PerfProfile = 1): engine time split into bridge calls and guest code, aggregated over slow
 * frames between scene changes so each level load gets one breakdown line */
static bool     s_prof_active = false;
static int64_t  s_load_engine_us = 0;
static uint32_t s_load_frames = 0;
static int64_t  s_sec_host_us = 0;

static const char *perf_stamp(void);

static void perf_write_loadprof(const char *label) {
    if (!s_perf_log || !s_prof_active || s_load_frames == 0) return;
    char top[512];
    int64_t host_us = 0;
    uint32_t calls = 0;
    host_prof_aggregate_top(8, top, sizeof(top), &host_us, &calls);
    char hot[900];
    host_prof_sample_top(8, hot, sizeof(hot));
    fprintf(s_perf_log, "[LOADPROF %s t=%s] slow_frames=%u engine=%.0fms = host_calls %.0fms (%u calls) + guest_code %.0fms | top: %s\n",
            label, perf_stamp(), s_load_frames, s_load_engine_us / 1000.0, host_us / 1000.0, calls,
            (s_load_engine_us - host_us) / 1000.0, top);
    fprintf(s_perf_log, "[LOADPROF guest hot] %s\n", hot);
    fflush(s_perf_log);
    host_prof_aggregate_reset();
    s_load_engine_us = 0;
    s_load_frames = 0;
}

int64_t perf_now_us(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (t.QuadPart * 1000000LL) / s_perf_qpf;
}

/* Always initialize the QPC frequency (the frame limiter depends on it in every build) */
void perf_init(void) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    s_perf_qpf = f.QuadPart;
}

/* "HH:MM:SS.mmm" since the log was opened - lets spikes be matched to a run recording */
static const char *perf_stamp(void) {
    static char buf[32];
    int64_t ms = (perf_now_us() - s_perf_start_us) / 1000;
    if (ms < 0) ms = 0;
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d", (int)(ms / 3600000), (int)((ms / 60000) % 60),
             (int)((ms / 1000) % 60), (int)(ms % 1000));
    return buf;
}

struct PerfMemCounters {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
};

static size_t perf_working_set_mb(void) {
    typedef BOOL (WINAPI *PFN_K32GetProcessMemoryInfo)(HANDLE, PerfMemCounters*, DWORD);
    static PFN_K32GetProcessMemoryInfo fn = nullptr;
    static bool resolved = false;
    if (!resolved) {
        resolved = true;
        HMODULE k = GetModuleHandleA("kernel32.dll");
        if (k) fn = (PFN_K32GetProcessMemoryInfo)(void*)GetProcAddress(k, "K32GetProcessMemoryInfo");
    }
    PerfMemCounters pmc = {};
    pmc.cb = sizeof(pmc);
    if (fn && fn(GetCurrentProcess(), &pmc, sizeof(pmc))) return pmc.WorkingSetSize / (1024 * 1024);
    return 0;
}

/* Opens logs/perf_<date>_<time>.log (one file per run) and writes a header describing the setup.
 * Call after the config is loaded and the GL context / presentation mode are known. */
void perf_open_log(void) {
    s_perf_enabled = g_debug_mode || g_config.perf_log;
    if (!s_perf_enabled) return;
    s_prof_active = g_config.perf_profile;
    host_prof_enable(s_prof_active ? 1 : 0);

    _mkdir("logs");
    char path[128];
    time_t now = time(nullptr);
    struct tm *lt = localtime(&now);
    if (lt) {
        snprintf(path, sizeof(path), "logs/perf_%04d%02d%02d_%02d%02d%02d.log",
                 lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday, lt->tm_hour, lt->tm_min, lt->tm_sec);
    } else {
        snprintf(path, sizeof(path), "logs/perf_latest.log");
    }
    s_perf_log = fopen(path, "w");
    s_perf_start_us = perf_now_us();
    if (!s_perf_log) return;

    fprintf(s_perf_log, "# Prince of Persia: Shadow and the Flame - Reignited performance log | build=%s\n", BUILD_TAG);
    fprintf(s_perf_log, "# gpu=\"%s\" | gpu_preference=%d | display=%d Hz\n",
            g_video.gl_renderer ? g_video.gl_renderer : "?", g_config.gpu_preference, g_video.display_hz);
    fprintf(s_perf_log, "# window=%dx%d render=%dx%d fullscreen=%d | offscreen=%d msaa_requested=%d | af=%d\n",
            g_video.window_w, g_video.window_h, g_video.render_w, g_video.render_h, (int)g_config.fullscreen,
            (int)g_video.offscreen, g_config.msaa, g_config.anisotropic);
    fprintf(s_perf_log, "# vsync=%d mode=%s | fps_limit=%d | vsync_mode_cfg=%d present_delay_ms=%.1f\n",
            (int)g_config.vsync, pacing_mode_name(g_video.pacing), g_config.fps_limit, g_config.vsync_mode,
            g_config.present_delay_ms);
    fprintf(s_perf_log, "# [PERF]: fps avg p50 p95 p99 max (ms/frame) | engine, dwm (refresh wait), present (blit), "
                        "swap, sleep (avg ms) | over = frames > refresh+4ms, missed = frames > 1.5 refreshes | "
                        "ws = working set MB | dwm_missed/dropped = compositor counters\n");
    fprintf(s_perf_log, "# [SPIKE]: single slow frame with its phase breakdown and a likely cause\n");
    fprintf(s_perf_log, "# profile=%d: spikes show host (bridge calls: file reads, GL uploads, audio...) vs guest (game code + JIT); [LOADPROF] sums slow frames per level load\n", (int)s_prof_active);
    fflush(s_perf_log);
}

/* Call at the start of every frame to snapshot heap counters */
void perf_frame_begin(void) {
    s_perf_malloc_prev = bridge_libc_get_malloc_count();
    s_perf_free_prev   = bridge_libc_get_free_count();
    s_ph_dwm_us = s_ph_present_us = s_ph_swapcall_us = 0;
    if (s_prof_active) host_prof_frame_reset();
}

/* Record timing and write spike / per-second lines */
void perf_frame_end(int frame_no,
                            int64_t engine_us, int64_t swap_us, int64_t sleep_us) {
    int64_t total_us = engine_us + swap_us + sleep_us;

    uint64_t mallocs_this_frame = bridge_libc_get_malloc_count() - s_perf_malloc_prev;
    uint64_t frees_this_frame   = bridge_libc_get_free_count()   - s_perf_free_prev;
    /* Net allocation count this frame (positive = more mallocs than frees).
     * Stored as a count, not bytes - we cannot cheaply measure per-frame byte deltas. */
    int64_t heap_delta_allocs = (int64_t)mallocs_this_frame - (int64_t)frees_this_frame;

    FrameTimings ft = { total_us, engine_us, swap_us, sleep_us, heap_delta_allocs,
                        s_ph_dwm_us, s_ph_present_us, s_ph_swapcall_us };
    s_perf_window[s_perf_head] = ft;
    s_perf_head = (s_perf_head + 1) % PERF_WINDOW;
    if (s_perf_filled < PERF_WINDOW) s_perf_filled++;

    /* Frame budget: one refresh when presentation is vsynced, otherwise the FPS limit */
    bool paced_by_limit = (g_video.pacing == PACING_OFF) ? (g_config.fps_limit > 0) : (g_video.display_hz > 0);
    int64_t expected_us = (g_video.pacing == PACING_OFF)
        ? ((g_config.fps_limit > 0) ? (1000000LL / g_config.fps_limit) : 16667)
        : (1000000LL / (g_video.display_hz > 0 ? g_video.display_hz : 60));
    int64_t jitter_thresh = paced_by_limit ? (expected_us + 4000) : JITTER_US;

    s_run_frames++;
    s_run_sum_total_us += total_us;
    if (total_us > s_run_max_total_us) s_run_max_total_us = total_us;
    bool is_missed = paced_by_limit && total_us > (expected_us * 3) / 2;
    if (total_us >= jitter_thresh) { s_run_over_budget++; s_sec_over++; }
    if (is_missed) { s_run_missed_vsync++; s_sec_missed++; }

    /* Profile bookkeeping: slow engine frames feed the per-level-load breakdown */
    int64_t host_frame_us = s_prof_active ? host_prof_frame_total_us() : 0;
    s_sec_host_us += host_frame_us;
    if (s_prof_active && engine_us > 30000) {
        host_prof_aggregate_frame();
        s_load_engine_us += engine_us;
        s_load_frames++;
    }

    /* Scene transitions, so spikes can be matched to level loads */
    if (s_perf_scene != s_perf_last_scene) {
        perf_write_loadprof("before scene change");
        if (s_perf_log) {
            fprintf(s_perf_log, "[SCENE t=%s f=%d] scene 0x%08X -> 0x%08X ce_state=%u play=%d\n", perf_stamp(), frame_no,
                    s_perf_last_scene, s_perf_scene, s_perf_ce_state, (int)soft_mods_is_in_gameplay());
            fflush(s_perf_log);
        }
        s_perf_last_scene = s_perf_scene;
    }

    /* Immediate spike line */
    if (total_us >= jitter_thresh) {
        s_frame_jitter_total++;
        const char *cause = "other";
        if (engine_us > 8000)                           cause = "engine/CPU (asset load or heavy logic)";
        else if (heap_delta_allocs > 512)               cause = "allocation burst (asset load)";
        else if (s_ph_present_us > 4000)                cause = "GPU behind (present blit stalled)";
        else if (s_ph_dwm_us > expected_us + 2000)      cause = "compositor wait overran (missed refresh)";
        else if (s_ph_swapcall_us > 4000)               cause = "swap call stalled";
        else if (sleep_us > expected_us)                cause = "limiter";
        if (g_debug_mode) {
            printf("[SPIKE f=%d] total=%.2fms engine=%.2f dwm=%.2f present=%.2f swap=%.2f sleep=%.2f heap=%+ld -> %s\n",
                   frame_no, total_us / 1000.0, engine_us / 1000.0, s_ph_dwm_us / 1000.0, s_ph_present_us / 1000.0,
                   s_ph_swapcall_us / 1000.0, sleep_us / 1000.0, (long)heap_delta_allocs, cause);
        }
        /* Cap spike lines per second so a sustained slowdown cannot bloat the log (the PERF line still counts them) */
        if (s_perf_log && s_spike_lines_sec++ < 10) {
            char prof[600] = "";
            if (s_prof_active && engine_us > 8000) {
                char top[400];
                host_prof_frame_top(5, top, sizeof(top));
                snprintf(prof, sizeof(prof), " | host=%.2fms/%u guest=%.2fms top: %s", host_frame_us / 1000.0,
                         host_prof_frame_calls(), (engine_us - host_frame_us) / 1000.0, top);
            }
            fprintf(s_perf_log,
                    "[SPIKE t=%s f=%d] total=%.2fms engine=%.2f dwm=%.2f present=%.2f swap=%.2f sleep=%.2f"
                    " heap=%+ld scene=0x%08X ce=%u play=%d -> %s%s\n",
                    perf_stamp(), frame_no, total_us / 1000.0, engine_us / 1000.0, s_ph_dwm_us / 1000.0,
                    s_ph_present_us / 1000.0, s_ph_swapcall_us / 1000.0, sleep_us / 1000.0, (long)heap_delta_allocs,
                    s_perf_scene, s_perf_ce_state, (int)soft_mods_is_in_gameplay(), cause, prof);
            fflush(s_perf_log);
        }
    }

    /* Per-second summary */
    if (frame_no > 0 && frame_no % PERF_REPORT_INTERVAL == 0 && s_perf_filled > 0) {
        /* Sort a temp copy for percentiles */
        static int64_t tmp[PERF_WINDOW];
        int n = s_perf_filled;
        for (int i = 0; i < n; ++i) tmp[i] = s_perf_window[i].total_us;
        /* Insertion sort (n <= 300, cheap) */
        for (int i = 1; i < n; ++i) {
            int64_t key = tmp[i];
            int j = i - 1;
            while (j >= 0 && tmp[j] > key) { tmp[j+1] = tmp[j]; --j; }
            tmp[j+1] = key;
        }
        int64_t p50  = tmp[(int)(n * 0.50)];
        int64_t p95  = tmp[(int)(n * 0.95)];
        int64_t p99  = tmp[(int)(n * 0.99)];
        int64_t tmax = tmp[n - 1];

        /* Averages */
        int64_t sum_total = 0, sum_eng = 0, sum_swap = 0, sum_slp = 0, sum_hdelta = 0;
        int64_t sum_dwm = 0, sum_pres = 0, sum_swc = 0;
        for (int i = 0; i < n; ++i) {
            sum_total  += s_perf_window[i].total_us;
            sum_eng    += s_perf_window[i].engine_us;
            sum_swap   += s_perf_window[i].swap_us;
            sum_slp    += s_perf_window[i].sleep_us;
            sum_hdelta += s_perf_window[i].heap_delta_allocs;
            sum_dwm    += s_perf_window[i].dwm_us;
            sum_pres   += s_perf_window[i].present_us;
            sum_swc    += s_perf_window[i].swapcall_us;
        }
        double avg_ms  = (sum_total  / (double)n) / 1000.0;
        double eng_ms  = (sum_eng    / (double)n) / 1000.0;
        double swap_ms = (sum_swap   / (double)n) / 1000.0;
        double slp_ms  = (sum_slp    / (double)n) / 1000.0;
        double dwm_ms  = (sum_dwm    / (double)n) / 1000.0;
        double pres_ms = (sum_pres   / (double)n) / 1000.0;
        double swc_ms  = (sum_swc    / (double)n) / 1000.0;
        double fps     = (avg_ms > 0.0) ? (1000.0 / avg_ms) : 0.0;
        int64_t avg_hdelta = sum_hdelta / n;

        /* Compositor counters (deltas since the previous summary) */
        static uint64_t s_last_missed = 0, s_last_dropped = 0;
        long dwm_missed = 0, dwm_dropped = 0;
        DWM_TIMING_INFO timing = {};
        if (dwm_timing(&timing)) {
            dwm_missed  = (long)(timing.cFramesMissed  - s_last_missed);
            dwm_dropped = (long)(timing.cFramesDropped - s_last_dropped);
            s_last_missed  = timing.cFramesMissed;
            s_last_dropped = timing.cFramesDropped;
        }

        if (g_debug_mode) {
            printf("[PERF f=%d] fps=%.1f  avg=%.2fms  p50=%.2f  p95=%.2f  p99=%.2f  max=%.2f"
                   "  engine=%.2fms  swap=%.2fms  sleep=%.2fms  jitter=%lld  heap_delta=%+ld allocs/f\n",
                   frame_no, fps, avg_ms, p50/1000.0, p95/1000.0, p99/1000.0, tmax/1000.0,
                   eng_ms, swap_ms, slp_ms, (long long)s_frame_jitter_total, (long)avg_hdelta);
        }
        if (s_perf_log) {
            fprintf(s_perf_log,
                    "[PERF t=%s f=%d] fps=%.1f avg=%.2f p50=%.2f p95=%.2f p99=%.2f max=%.2f | engine=%.2f dwm=%.2f"
                    " present=%.2f swap=%.2f sleep=%.2f | over=%lld missed=%lld | heap=%+ld/f ws=%zuMB"
                    " dwm_missed=%+ld dropped=%+ld | host=%.2f | play=%d\n",
                    perf_stamp(), frame_no, fps, avg_ms, p50/1000.0, p95/1000.0, p99/1000.0, tmax/1000.0,
                    eng_ms, dwm_ms, pres_ms, swc_ms, slp_ms, (long long)s_sec_over, (long long)s_sec_missed,
                    (long)avg_hdelta, perf_working_set_mb(), dwm_missed, dwm_dropped,
                    s_prof_active ? (s_sec_host_us / (double)PERF_REPORT_INTERVAL) / 1000.0 : 0.0,
                    (int)soft_mods_is_in_gameplay());
            fflush(s_perf_log);
        }

        s_frame_jitter_total = 0;
        s_sec_over = 0;
        s_sec_missed = 0;
        s_spike_lines_sec = 0;
        s_sec_host_us = 0;
    }
}

/* Final run summary, written on a clean exit */
static void perf_write_summary(void) {
    if (!s_perf_log || s_run_frames == 0) return;
    perf_write_loadprof("final");
    fprintf(s_perf_log,
            "[SUMMARY t=%s] frames=%llu avg=%.2fms (%.1f fps) max=%.2fms over_budget=%llu (%.2f%%) missed_refresh=%llu (%.3f%%)\n",
            perf_stamp(), (unsigned long long)s_run_frames,
            (s_run_sum_total_us / (double)s_run_frames) / 1000.0,
            1000000.0 / (s_run_sum_total_us / (double)s_run_frames), s_run_max_total_us / 1000.0,
            (unsigned long long)s_run_over_budget, 100.0 * s_run_over_budget / s_run_frames,
            (unsigned long long)s_run_missed_vsync, 100.0 * s_run_missed_vsync / s_run_frames);
    fflush(s_perf_log);
}

bool perf_enabled(void) { return s_perf_enabled; }

void perf_set_scene(uint32_t scene, uint32_t engine_state) {
    s_perf_scene = scene;
    s_perf_ce_state = engine_state;
}

void perf_set_present_phases(int64_t dwm_us, int64_t present_us, int64_t swapcall_us) {
    s_ph_dwm_us = dwm_us;
    s_ph_present_us = present_us;
    s_ph_swapcall_us = swapcall_us;
}

void perf_close(void) {
    perf_write_summary();
    if (s_perf_log) {
        fclose(s_perf_log);
        s_perf_log = nullptr;
    }
}
