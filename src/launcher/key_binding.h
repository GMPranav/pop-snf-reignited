#pragma once
/* Key rebinding of the Controls tab: the action list, conflict swapping, Dolphin-style Escape handling and the
 * undo / redo history. */

#include <SDL2/SDL.h>
#include <stdint.h>
#include <vector>

#include "config.h"
#include "imgui.h"

constexpr uint32_t ESCAPE_HOLD_DURATION_MS = 750;
constexpr uint32_t ESCAPE_DOUBLE_TAP_MS = 400;

/* The capture in progress */
struct RebindState {
    int action = -1;              /* index into get_action_defs(), -1 = not capturing */
    bool gamepad = false;
    bool secondary = false;
    uint32_t start_ticks = 0;

    bool escape_held = false;     /* holding Escape binds Escape itself */
    uint32_t escape_hold_start = 0;
    uint32_t last_escape_tap = 0; /* a second tap in time also binds it, a single one cancels */

    /* Screen rectangles of the prompt's Clear / Cancel buttons (clicks on them must not become binds) */
    ImVec2 clear_min, clear_max, cancel_min, cancel_max;
};

extern RebindState g_rebind;

struct ActionDef {
    const char *name;
    int *primary_key;
    int *sec_key;
    int *pad_btn;
};

std::vector<ActionDef> get_action_defs(GameConfig &cfg);

void begin_rebinding(int action, bool gamepad, bool secondary);
void cancel_rebinding(void);

/* Binds new_bind to a slot, giving whatever held it the slot's old value */
void apply_bind_with_swap(GameConfig &cfg, int action_idx, bool is_sec, int new_bind, bool is_gamepad);

/* Feeds an SDL event to the capture in progress. */
void rebinding_handle_event(GameConfig &cfg, const SDL_Event &event);
/* Once per frame: completes an Escape hold, or cancels after a single tap. */
void rebinding_update(GameConfig &cfg);

void push_undo_state(const GameConfig &cfg);
void clear_undo_history(void);
bool can_undo(void);
bool can_redo(void);
void perform_undo(GameConfig &cfg);
void perform_redo(GameConfig &cfg);
