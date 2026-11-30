#pragma once
/*
 * Per-frame performance profiler. With --debug or PerfLog = 1 it writes logs/perf_<date>_<time>.log: a summary line
 * per second, a line for every slow frame with its phase breakdown and likely cause, and a run summary.
 */
#include <stdint.h>

/* Initializes the timer. Must run in every build: the frame limiter uses perf_now_us(). */
void perf_init(void);
int64_t perf_now_us(void);

/* Opens the log; call once the configuration, GL context and pacing mode are known. */
void perf_open_log(void);
bool perf_enabled(void);

void perf_frame_begin(void);
void perf_set_scene(uint32_t scene, uint32_t engine_state);
void perf_set_present_phases(int64_t dwm_us, int64_t present_us, int64_t swapcall_us);
void perf_frame_end(int frame_no, int64_t engine_us, int64_t swap_us, int64_t sleep_us);

/* Writes the run summary and closes the log. */
void perf_close(void);
