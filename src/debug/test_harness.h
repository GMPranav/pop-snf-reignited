#pragma once
/*
 * Scripted runs for regression testing (--frames, --menu, --action, --tap, --screenshot-interval). Compiled into
 * the game only when the CMake option SNF_TEST_HARNESS is on (default for Debug builds); release builds get the
 * empty stubs below. See WORKSPACE_GUIDE.md for the commands.
 */
#include "host/engine_api.h"

#if SNF_TEST_HARNESS

/* Consumes the harness option at argv[i] (advancing i past its value). False if it is not a harness option. */
bool test_harness_parse_arg(int &i, int argc, char **argv);
void test_harness_announce(void);
/* True once the --frames limit is passed */
bool test_harness_frame_limit_reached(int frame);
/* Injects the scripted input after an engine frame and takes the scripted screenshots (debug mode) */
void test_harness_after_frame(Engine &engine, int frame);

#else

static inline bool test_harness_parse_arg(int &, int, char **) { return false; }
static inline void test_harness_announce(void) {}
static inline bool test_harness_frame_limit_reached(int) { return false; }
static inline void test_harness_after_frame(Engine &, int) {}

#endif
