#pragma once
/* Reading the engine's own state each frame: diagnostics, start-up fix-ups and quit detection. */

#include <stdint.h>
#include "engine_api.h"

/* Engine fields read from guest memory after a frame; zero while the objects do not exist yet */
struct EngineSnapshot {
    uint32_t client_engine = 0, ce_state = 0;
    uint8_t ce_p68 = 0, ce_p69 = 0;
    uint32_t game = 0, opt_render = 0, game_players = 0;
    uint8_t game_run = 0xFF;
    uint32_t gfx_driver = 0, gfx_context = 0;
    uint32_t p0 = 0, p0_flags = 0, p0_camera = 0, p0_hud = 0, p0_scene = 0;
    uint8_t p0_8d = 0, p0_8e = 0;
    float p0_view_w = 0, p0_view_h = 0;
    uint32_t hud_count = 0, want_swap = 0;
};

EngineSnapshot engine_read_snapshot(Engine &engine);

/* Debug runs: once a second (and on state changes) prints frame, memory and VSync diagnostics. */
void engine_report_telemetry(const EngineSnapshot &s, int frame, uint32_t run_result, uint32_t passed_first_frame);

/* Keeps rendering enabled and kick-starts the game during start-up.
 * Returns true when the player has quit from inside the game. */
bool engine_apply_frame_fixups(Engine &engine, const EngineSnapshot &s, int frame);
