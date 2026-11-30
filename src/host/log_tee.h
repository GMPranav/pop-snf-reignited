#pragma once

/* Debug runs: copies everything written to stdout/stderr to pop_pc.log and logs/pop_pc_<date>_<time>.log. */
void log_tee_start(void);
void log_tee_close(void);
