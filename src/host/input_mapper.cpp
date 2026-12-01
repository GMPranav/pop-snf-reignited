#include "input_mapper.h"
#include "input_bindings.h"
#include "log.h"
#include "screenshots.h"
#include "video.h"
#include "build_version.h"
#include "config.h"
#include "mods/soft_mods.h"

#include <stdio.h>
#include <vector>

namespace {

SDL_GameController *s_controller = nullptr;
bool s_stick_up = false, s_stick_down = false, s_stick_left = false, s_stick_right = false;
bool s_trigger_lt = false, s_trigger_rt = false;
int s_active_mouse_key = 0;   /* pressed by a mouse button, so the release is always paired */

constexpr int WHEEL_PULSE_FRAMES = 3;
struct WheelPulse {
    int keycode;
    int frames_remaining;
};
std::vector<WheelPulse> s_wheel_pulses;
bool s_potion_press_taken = false; /* the current press was answered here, so its release is ignored too */

/* Every bound action goes through here. In gameplay the engine's own handling of the potion key drinks twice (when it
 * goes down and again when it comes up), so a press sends the event of the on-screen potion button instead. Menus,
 * where the same key means "next tab", get the key. */
void send_action(Engine &engine, int keycode, bool down) {
    if (keycode == AKEYCODE_BUTTON_R1) {
        if (down && soft_mods_is_in_gameplay()) {
            s_potion_press_taken = true;
            engine_send_ai_event(engine, "aiPlayerManager", "onDrinkPotion");
            return;
        }
        if (!down && s_potion_press_taken) {
            s_potion_press_taken = false;
            return;
        }
    }
    engine_send_key(engine, keycode, down);
}

void send_pad_button(Engine &engine, int button, bool down) {
    int key = action_for_pad_button(g_config, button);
    if (key != AKEYCODE_NONE) send_action(engine, key, down);
}

/* One half of an analog stick, with hysteresis: pressed beyond +-0.5, released inside 0.2 */
void update_stick_direction(Engine &engine, float value, bool &pressed, int keycode) {
    if (value > 0.5f && !pressed) {
        engine_send_key(engine, keycode, true);
        pressed = true;
    }
    if (value < 0.2f && pressed) {
        engine_send_key(engine, keycode, false);
        pressed = false;
    }
}

void update_trigger(Engine &engine, int value, bool &pressed, int bind) {
    if (value > 16000 && !pressed) {
        send_pad_button(engine, bind, true);
        pressed = true;
    } else if (value < 8000 && pressed) {
        send_pad_button(engine, bind, false);
        pressed = false;
    }
}

void handle_key(Engine &engine, const SDL_KeyboardEvent &key) {
    // Ignore OS auto-repeat: forwarding every repeat as its own engineOnKeyboardKeyDown() call leaks guest heap.
    // The original touchscreen build only ever sees one discrete event per tap.
    if (key.repeat) return;
    const bool down = key.type == SDL_KEYDOWN;
    const SDL_Scancode sc = key.keysym.scancode;

    int action = action_for_bind(g_config, sc);
    if (action != AKEYCODE_NONE) {
        send_action(engine, action, down);
    } else if (down && (sc == SDL_SCANCODE_F12 || sc == SDL_SCANCODE_PRINTSCREEN)) {
        static int s_count = 0;
        char name[128];
        snprintf(name, sizeof(name), "%s_manual_%03d.bmp", BUILD_TAG, ++s_count);
        screenshot_save(name);
        printf("[+] Manual screenshot captured: %s%s\n", screenshot_dir(), name);
    }
}

void handle_wheel(Engine &engine, const SDL_MouseWheelEvent &wheel) {
    int dy = wheel.y;
    int dx = wheel.x;
    if (wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
        dy = -dy;
        dx = -dx;
    }
    int bind = 0;
    if (dy > 0) bind = MOUSE_BIND_WHEEL_UP;
    else if (dy < 0) bind = MOUSE_BIND_WHEEL_DOWN;
    else if (dx > 0) bind = MOUSE_BIND_WHEEL_RIGHT;
    else if (dx < 0) bind = MOUSE_BIND_WHEEL_LEFT;

    if (bind == 0 || !soft_mods_is_in_gameplay()) return;
    int action = action_for_bind(g_config, bind);
    if (action == AKEYCODE_NONE) return;

    // A wheel tick has no release: hold the key for a few frames
    for (WheelPulse &p : s_wheel_pulses) {
        if (p.keycode == action) {
            p.frames_remaining = WHEEL_PULSE_FRAMES;
            return;
        }
    }
    send_action(engine, action, true);
    s_wheel_pulses.push_back({ action, WHEEL_PULSE_FRAMES });
}

void handle_mouse_motion(Engine &engine, const SDL_MouseMotionEvent &motion) {
    float x = (float)motion.x;
    float y = (float)motion.y;
    video_window_to_render(x, y);
    engine_mouse_hover(engine, x, y, g_video.render_w, g_video.render_h);
}

void handle_mouse_button(Engine &engine, const SDL_MouseButtonEvent &button) {
    const bool down = button.type == SDL_MOUSEBUTTONDOWN;
    const int action = action_for_bind(g_config, mouse_to_bind(button.button));

    // Action keys from mouse inputs are state-gated: only active in gameplay. In menus and dialogs mouse buttons act
    // strictly as pointer clicks, so controller shortcuts (e.g. Y=Store) cannot preempt clicks.
    // Back / Pause stay usable from the mouse in menus (e.g. to unpause).
    const bool always_allowed = (action == AKEYCODE_BACK || action == AKEYCODE_BUTTON_START);
    if (action != AKEYCODE_NONE && down && (soft_mods_is_in_gameplay() || always_allowed)) {
        send_action(engine, action, true);
        s_active_mouse_key = action;
    } else if (action != AKEYCODE_NONE && !down && s_active_mouse_key == action) {
        // Release is always paired with its press, even if gameplay state changed meanwhile
        send_action(engine, action, false);
        s_active_mouse_key = 0;
    }

    // Left mouse button also delivers UI click/touch events for menus & UI
    if (button.button == SDL_BUTTON_LEFT) {
        float x = (float)button.x;
        float y = (float)button.y;
        video_window_to_render(x, y);
        engine_mouse_button(engine, x, y, down);
        engine_touch(engine, x, y, down ? TOUCH_PHASE_DOWN : TOUCH_PHASE_UP, g_video.render_w, g_video.render_h);
    }
}

}  // namespace

void input_open_controller(void) {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            s_controller = SDL_GameControllerOpen(i);
            if (s_controller) {
                if (g_debug_mode) printf("[+] Game controller connected: %s\n", SDL_GameControllerName(s_controller));
                break;
            }
        }
    }
}

void input_close_controller(void) {
    if (s_controller) SDL_GameControllerClose(s_controller);
    s_controller = nullptr;
}

void input_handle_event(Engine &engine, const SDL_Event &event) {
    switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            handle_key(engine, event.key);
            break;

        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            send_pad_button(engine, event.cbutton.button, event.type == SDL_CONTROLLERBUTTONDOWN);
            break;

        case SDL_CONTROLLERAXISMOTION: {
            const float value = event.caxis.value / 32767.0f;
            if (event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                update_stick_direction(engine, -value, s_stick_left, AKEYCODE_DPAD_LEFT);
                update_stick_direction(engine, value, s_stick_right, AKEYCODE_DPAD_RIGHT);
            } else if (event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                update_stick_direction(engine, -value, s_stick_up, AKEYCODE_DPAD_UP);
                update_stick_direction(engine, value, s_stick_down, AKEYCODE_DPAD_DOWN);
            } else if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                update_trigger(engine, event.caxis.value, s_trigger_lt, PAD_BIND_LT);
            } else if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                update_trigger(engine, event.caxis.value, s_trigger_rt, PAD_BIND_RT);
            }
            break;
        }

        case SDL_CONTROLLERDEVICEADDED:
            if (!s_controller) {
                s_controller = SDL_GameControllerOpen(event.cdevice.which);
                if (s_controller && g_debug_mode) {
                    printf("[+] Game controller connected: %s\n", SDL_GameControllerName(s_controller));
                }
            }
            break;

        case SDL_CONTROLLERDEVICEREMOVED:
            if (s_controller) {
                SDL_Joystick *joystick = SDL_GameControllerGetJoystick(s_controller);
                if (joystick && SDL_JoystickInstanceID(joystick) == event.cdevice.which) {
                    if (g_debug_mode) printf("[-] Game controller disconnected: %s\n", SDL_GameControllerName(s_controller));
                    input_close_controller();
                }
            }
            break;

        case SDL_MOUSEWHEEL:
            handle_wheel(engine, event.wheel);
            break;

        case SDL_MOUSEMOTION:
            handle_mouse_motion(engine, event.motion);
            break;

        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            handle_mouse_button(engine, event.button);
            break;
    }
}

void input_update(Engine &engine) {
    for (size_t i = 0; i < s_wheel_pulses.size(); ) {
        if (--s_wheel_pulses[i].frames_remaining <= 0) {
            send_action(engine, s_wheel_pulses[i].keycode, false);
            s_wheel_pulses.erase(s_wheel_pulses.begin() + i);
        } else {
            ++i;
        }
    }
}
