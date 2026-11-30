#include "key_binding.h"

RebindState g_rebind;

// Undo / Redo History
static std::vector<GameConfig> s_undo_stack;
static std::vector<GameConfig> s_redo_stack;
static const size_t MAX_UNDO_LEVELS = 50;

void push_undo_state(const GameConfig &cfg) {
    s_undo_stack.push_back(cfg);
    if (s_undo_stack.size() > MAX_UNDO_LEVELS) {
        s_undo_stack.erase(s_undo_stack.begin());
    }
    s_redo_stack.clear();
}

void clear_undo_history(void) {
    s_undo_stack.clear();
    s_redo_stack.clear();
}

bool can_undo(void) { return !s_undo_stack.empty(); }
bool can_redo(void) { return !s_redo_stack.empty(); }

void perform_undo(GameConfig &cfg) {
    if (s_undo_stack.empty()) return;
    s_redo_stack.push_back(cfg);
    cfg = s_undo_stack.back();
    s_undo_stack.pop_back();
}

void perform_redo(GameConfig &cfg) {
    if (s_redo_stack.empty()) return;
    s_undo_stack.push_back(cfg);
    cfg = s_redo_stack.back();
    s_redo_stack.pop_back();
}

std::vector<ActionDef> get_action_defs(GameConfig &cfg) {
    return {
        { "Move Up",                     &cfg.key_up,     &cfg.key_sec_up,     &cfg.pad_up },
        { "Move Down",                   &cfg.key_down,   &cfg.key_sec_down,   &cfg.pad_down },
        { "Move Left",                   &cfg.key_left,   &cfg.key_sec_left,   &cfg.pad_left },
        { "Move Right",                  &cfg.key_right,  &cfg.key_sec_right,  &cfg.pad_right },
        { "Attack",                      &cfg.key_attack, &cfg.key_sec_attack, &cfg.pad_attack },
        { "Jump / Forward Slash",        &cfg.key_jump,   &cfg.key_sec_jump,   &cfg.pad_jump },
        { "Roll / Interact / Up Slash",  &cfg.key_roll,   &cfg.key_sec_roll,   &cfg.pad_roll },
        { "Stealth Walk / Block",        &cfg.key_block,  &cfg.key_sec_block,  &cfg.pad_block },
        { "Use Healing Potion",          &cfg.key_potion, &cfg.key_sec_potion, &cfg.pad_potion },
        { "Back / Cancel",               &cfg.key_back,   &cfg.key_sec_back,   &cfg.pad_back },
        { "Pause Game",                  &cfg.key_pause,  &cfg.key_sec_pause,  &cfg.pad_pause },
    };
}

void begin_rebinding(int action, bool gamepad, bool secondary) {
    g_rebind.action = action;
    g_rebind.gamepad = gamepad;
    g_rebind.secondary = secondary;
    g_rebind.start_ticks = SDL_GetTicks();
    g_rebind.escape_held = false;
    g_rebind.escape_hold_start = 0;
    g_rebind.last_escape_tap = 0;
}

void cancel_rebinding(void) {
    g_rebind.action = -1;
    g_rebind.escape_held = false;
    g_rebind.escape_hold_start = 0;
    g_rebind.last_escape_tap = 0;
}

void apply_bind_with_swap(GameConfig &cfg, int action_idx, bool is_sec, int new_bind, bool is_gamepad) {
    auto actions = get_action_defs(cfg);
    if (action_idx < 0 || action_idx >= (int)actions.size()) return;

    if (is_gamepad) {
        int *target = actions[action_idx].pad_btn;
        if (!target) return;
        int old_val = *target;
        if (old_val == new_bind) return;

        push_undo_state(cfg);

        if (new_bind >= 0) {
            for (size_t i = 0; i < actions.size(); ++i) {
                if ((int)i == action_idx) continue;
                if (actions[i].pad_btn && *actions[i].pad_btn == new_bind) {
                    *actions[i].pad_btn = old_val;
                    old_val = -1;
                }
            }
        }
        *target = new_bind;
    } else {
        int *target = is_sec ? actions[action_idx].sec_key : actions[action_idx].primary_key;
        if (!target) return;
        int old_val = *target;
        if (old_val == new_bind) return;

        push_undo_state(cfg);

        if (new_bind != 0) {
            for (size_t i = 0; i < actions.size(); ++i) {
                // Check primary slot
                if (!((int)i == action_idx && !is_sec)) {
                    if (actions[i].primary_key && *actions[i].primary_key == new_bind) {
                        *actions[i].primary_key = old_val;
                        old_val = 0;
                    }
                }
                // Check secondary slot
                if (!((int)i == action_idx && is_sec)) {
                    if (actions[i].sec_key && *actions[i].sec_key == new_bind) {
                        *actions[i].sec_key = old_val;
                        old_val = 0;
                    }
                }
            }
        }
        *target = new_bind;
    }
}

/* Binds the captured input and ends the capture */
static void finish_rebinding(GameConfig &cfg, int new_bind) {
    apply_bind_with_swap(cfg, g_rebind.action, g_rebind.gamepad ? false : g_rebind.secondary, new_bind, g_rebind.gamepad);
    cancel_rebinding();
}

static bool inside(float x, float y, const ImVec2 &min, const ImVec2 &max) {
    return x >= min.x && x <= max.x && y >= min.y && y <= max.y;
}

/* Input arriving right after the click that started the capture is that click's own tail */
static bool capture_settled(void) { return SDL_GetTicks() - g_rebind.start_ticks > 150; }

void rebinding_handle_event(GameConfig &cfg, const SDL_Event &event) {
    if (g_rebind.action < 0) return;

    if (event.type == SDL_KEYDOWN) {
        if (!capture_settled()) return;
        const SDL_Scancode sc = event.key.keysym.scancode;
        if (sc == SDL_SCANCODE_ESCAPE) {
            if (g_rebind.gamepad) {
                cancel_rebinding();
            } else if (!event.key.repeat) {
                const uint32_t now = SDL_GetTicks();
                if (g_rebind.last_escape_tap > 0 && (now - g_rebind.last_escape_tap < ESCAPE_DOUBLE_TAP_MS)) {
                    finish_rebinding(cfg, SDL_SCANCODE_ESCAPE); // double tap
                } else {
                    g_rebind.escape_held = true;
                    g_rebind.escape_hold_start = now;
                }
            }
        } else if (!g_rebind.gamepad) {
            finish_rebinding(cfg, sc);
        }
    } else if (event.type == SDL_KEYUP) {
        if (!g_rebind.gamepad && event.key.keysym.scancode == SDL_SCANCODE_ESCAPE && g_rebind.escape_held) {
            const uint32_t held = SDL_GetTicks() - g_rebind.escape_hold_start;
            g_rebind.escape_held = false;
            if (held < ESCAPE_HOLD_DURATION_MS) g_rebind.last_escape_tap = SDL_GetTicks();
        }
    } else if (event.type == SDL_MOUSEWHEEL) {
        if (g_rebind.gamepad) return;
        int dy = event.wheel.y;
        int dx = event.wheel.x;
        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
            dy = -dy;
            dx = -dx;
        }
        int bind = 0;
        if (dy > 0) bind = MOUSE_BIND_WHEEL_UP;
        else if (dy < 0) bind = MOUSE_BIND_WHEEL_DOWN;
        else if (dx > 0) bind = MOUSE_BIND_WHEEL_RIGHT;
        else if (dx < 0) bind = MOUSE_BIND_WHEEL_LEFT;
        if (bind != 0) finish_rebinding(cfg, bind);
    } else if (event.type == SDL_MOUSEBUTTONDOWN) {
        if (!capture_settled()) return;
        const float x = (float)event.button.x;
        const float y = (float)event.button.y;
        if (event.button.button == SDL_BUTTON_LEFT) {
            if (inside(x, y, g_rebind.clear_min, g_rebind.clear_max)) {
                finish_rebinding(cfg, g_rebind.gamepad ? -1 : 0);
            } else if (inside(x, y, g_rebind.cancel_min, g_rebind.cancel_max)) {
                cancel_rebinding();
            } else if (!g_rebind.gamepad) {
                finish_rebinding(cfg, MOUSE_BIND_LMB);
            }
        } else if (!g_rebind.gamepad) {
            finish_rebinding(cfg, mouse_to_bind(event.button.button));
        }
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        if (g_rebind.gamepad) finish_rebinding(cfg, event.cbutton.button);
    } else if (event.type == SDL_CONTROLLERAXISMOTION) {
        if (!g_rebind.gamepad || event.caxis.value <= 16000) return;
        if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) finish_rebinding(cfg, PAD_BIND_LT);
        else if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) finish_rebinding(cfg, PAD_BIND_RT);
    }
}

void rebinding_update(GameConfig &cfg) {
    if (g_rebind.action < 0) return;
    const uint32_t now = SDL_GetTicks();
    if (g_rebind.escape_held) {
        if (now - g_rebind.escape_hold_start >= ESCAPE_HOLD_DURATION_MS) finish_rebinding(cfg, SDL_SCANCODE_ESCAPE);
    } else if (g_rebind.last_escape_tap > 0 && now - g_rebind.last_escape_tap >= ESCAPE_DOUBLE_TAP_MS) {
        cancel_rebinding();
    }
}
