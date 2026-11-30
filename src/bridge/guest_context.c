#include "libc_internal.h"
#include <stdio.h>

/* State shared by every bridge: the guest registers of the SVC being dispatched, the extra return register,
 * the debug switch and the "where are we in the game" identifiers used to stamp diagnostics. */
uint32_t g_guest_lr = 0;
uint32_t g_guest_pc = 0;
uint32_t g_guest_ret_r1 = 0;
int g_has_guest_ret_r1 = 0;

int s_libc_debug_mode = 0;

void bridge_libc_set_debug_mode(int enabled) {
    s_libc_debug_mode = enabled;
}

/* --- Scene/level context -------------------------------------------------
 * main.cpp already reverse-engineers a handful of engine object pointers
 * every single frame (current scene, current "game" object, engine state).
 * It feeds the current values in here once per frame via
 * bridge_libc_set_scene_context() so that anything logged from in here -
 * a new leak-tracking entry, a missing-asset lookup, an OOM print - can be
 * stamped with exactly which scene/level was active, instead of only being
 * cross-referenceable against the nearest once-per-second [FRAME] line. */
uint32_t g_ctx_scene    = 0;
uint32_t g_ctx_game     = 0;
uint32_t g_ctx_ce_state = 0;
uint32_t g_ctx_frame    = 0;

void bridge_libc_set_scene_context(uint32_t scene_ptr, uint32_t game_ptr, uint32_t ce_state, uint32_t frame_no) {
    if (s_libc_debug_mode && scene_ptr != g_ctx_scene) {
        fprintf(stderr, "[SCENE] frame=%u scene 0x%08X -> 0x%08X (game=0x%08X ce_state=%u)\n",
                frame_no, g_ctx_scene, scene_ptr, game_ptr, ce_state);
    }
    g_ctx_scene    = scene_ptr;
    g_ctx_game     = game_ptr;
    g_ctx_ce_state = ce_state;
    g_ctx_frame    = frame_no;
}
