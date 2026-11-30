#include "test_harness.h"
#include "host/input_bindings.h"
#include "host/log.h"
#include "host/screenshots.h"
#include "host/video.h"
#include "build_version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

/* A scripted pointer click: down at `frame`, up two frames later, optionally with the AI event the click triggers
 * (so a menu opens even if the coordinates miss at another resolution). Coordinates are for 1280x720 unless noted. */
struct Click {
    const char *name;
    int frame;
    float x, y;
    const char *ai;
    const char *event;
};

/* A scripted key press: down at `frame`, up `hold` frames later */
struct KeyPress {
    const char *name;
    int frame;
    int keycode;
    int hold;
};

int s_max_frames = 0;
int s_tap_frame = 0;
int s_screenshot_interval = 0;
bool s_level1_play = false;
Click s_menu = {};      /* --menu */
Click s_action = {};    /* --action */
std::vector<KeyPress> s_keys;

const Click kMenus[] = {
    { "world_map", 200, 180.0f, 300.0f, "MainAI", "onWorldMap" },
    { "extras",    200, 300.0f, 615.0f, "MainAI", "onShowExtras" },
    { "settings",  200, 50.0f, 570.0f, "MainAI", "onSettingsScreen" },
    { "coins",     200, 1195.0f, 540.0f, "aiStoreManager", "onShowStore" },
    { "new_game",  200, 180.0f, 195.0f, "MainAI", "onNewGame" },
};

struct ActionClick {
    Click click;
    int min_frames;
};
/* The store tab icons sit at the very bottom strip; their coordinates were measured on a 1456x816 phone capture
 * and scaled by 1280/1456, 720/816. */
const ActionClick kActionClicks[] = {
    { { "back",         200, 55.0f, 45.0f, nullptr, nullptr }, 320 },
    { { "inventory",    200, 430.0f, 45.0f, nullptr, nullptr }, 320 },
    { { "store_tab",    200, 230.0f, 45.0f, nullptr, nullptr }, 320 },
    { { "level1",       200, 600.0f, 180.0f, nullptr, nullptr }, 360 },
    { { "friends",      200, 150.0f, 450.0f, nullptr, nullptr }, 320 },
    { { "weapons",      250, 280.0f, 960.0f, nullptr, nullptr }, 320 },
    { { "potions",      250, 712.0f, 892.0f, nullptr, nullptr }, 320 },
    { { "combos",       250, 560.0f, 960.0f, nullptr, nullptr }, 320 },
    { { "bundles",      250, 700.0f, 960.0f, nullptr, nullptr }, 320 },
    { { "buy_sword",    230, 1090.0f, 641.0f, "aiStoreAndInv", "onOKButtonPress" }, 320 },
    { { "achievements", 250, 300.0f, 265.0f, "MainAI", "onShowAchievements" }, 350 },
};

void require_frames(int frames) {
    if (s_max_frames < frames) s_max_frames = frames;
}

void select_menu(const char *name) {
    if (strcmp(name, "worldmap") == 0) name = "world_map";
    if (strcmp(name, "store") == 0) name = "coins";
    if (strcmp(name, "newgame") == 0) name = "new_game";
    s_tap_frame = 70;
    if (s_max_frames == 0) s_max_frames = 300;
    for (const Click &menu : kMenus) {
        if (strcmp(menu.name, name) == 0) {
            s_menu = menu;
            if (strcmp(name, "new_game") == 0) {
                s_level1_play = true;
                require_frames(1750);
            }
            return;
        }
    }
    fprintf(stderr, "[-] Unknown menu name: %s\n", name);
}

void select_action(const char *name) {
    require_frames(320);
    if (strcmp(name, "buy") == 0) name = "buy_sword";
    if (strcmp(name, "quit") == 0) {
        s_keys.push_back({ "key_back", 200, AKEYCODE_BACK, 2 });
        s_action = { "quit_yes", 225, 820.0f, 355.0f, "MainAI", "onExitConfirmYes" };
        return;
    }
    if (strcmp(name, "esc") == 0 || strcmp(name, "key_back") == 0) {
        s_keys.push_back({ "key_back", 200, AKEYCODE_BACK, 2 });
        return;
    }
    if (strcmp(name, "r1") == 0 || strcmp(name, "tab_next") == 0) {
        s_keys.push_back({ "tab_next", 200, AKEYCODE_BUTTON_R1, 2 });
        return;
    }
    if (strcmp(name, "l1") == 0 || strcmp(name, "tab_prev") == 0) {
        s_keys.push_back({ "tab_prev", 200, AKEYCODE_BUTTON_L1, 2 });
        return;
    }
    if (strcmp(name, "confirm") == 0 || strcmp(name, "a") == 0) {
        s_keys.push_back({ "confirm", 200, AKEYCODE_BUTTON_A, 2 });
        return;
    }
    if (strcmp(name, "level1_play") == 0) {
        s_level1_play = true;
        s_keys.push_back({ "confirm", 200, AKEYCODE_BUTTON_A, 2 });
        s_keys.push_back({ "play", 360, AKEYCODE_BUTTON_A, 2 });
        require_frames(1200);
        return;
    }
    for (const ActionClick &action : kActionClicks) {
        if (strcmp(action.click.name, name) == 0) {
            s_action = action.click;
            require_frames(action.min_frames);
            return;
        }
    }
    fprintf(stderr, "[-] Unknown action: %s\n", name);
}

/* The in-game controls of --level1_play: the storybook and intro cinematic play out until the Prince lands in the
 * courtyard (around frame 1250-1300), then each control is exercised once. Keycodes follow input_bindings.cpp. */
const KeyPress kLevel1Script[] = {
    { "MOVE RIGHT", 1320, AKEYCODE_DPAD_RIGHT, 80 },
    { "JUMP",       1430, AKEYCODE_BUTTON_X, 4 },
    { "ATTACK",     1480, AKEYCODE_BUTTON_Y, 4 },
    { "BLOCK",      1540, AKEYCODE_BUTTON_L1, 4 },
    { "ROLL",       1600, AKEYCODE_DPAD_CENTER, 4 },
};

void run_click(Engine &engine, const Click &click, int frame) {
    if (!click.name) return;
    const int w = g_video.render_w, h = g_video.render_h;
    if (frame == click.frame) {
        printf("[+] Frame %d: Simulating Mouse Down on '%s' (%0.1f, %0.1f)...\n", frame, click.name, click.x, click.y);
        engine_mouse_move(engine, click.x, click.y);
        engine_mouse_button(engine, click.x, click.y, true);
        engine_touch(engine, click.x, click.y, TOUCH_PHASE_DOWN, w, h);
        if (click.ai) engine_send_ai_event(engine, click.ai, click.event);
    } else if (frame == click.frame + 2) {
        printf("[+] Frame %d: Simulating Mouse Up on '%s' (%0.1f, %0.1f)...\n", frame, click.name, click.x, click.y);
        engine_mouse_button(engine, click.x, click.y, false);
        engine_touch(engine, click.x, click.y, TOUCH_PHASE_UP, w, h);
    }
}

void run_key(Engine &engine, const KeyPress &key, int frame) {
    if (frame == key.frame) {
        printf("[+] Frame %d: Simulating key '%s' (code %d) down...\n", frame, key.name, key.keycode);
        engine_send_key(engine, key.keycode, true);
    } else if (frame == key.frame + key.hold) {
        printf("[+] Frame %d: Simulating key '%s' (code %d) up...\n", frame, key.name, key.keycode);
        engine_send_key(engine, key.keycode, false);
    }
}

template <size_t N>
bool one_of(int frame, const int (&frames)[N]) {
    for (int f : frames) {
        if (f == frame) return true;
    }
    return false;
}

void take_screenshots(int frame) {
    if (!g_debug_mode) return;
    static const int level1_frames[] = { 500, 700, 850, 1000, 1100, 1200, 1250, 1300, 1350, 1400, 1450, 1500, 1550,
                                         1600, 1650, 1700 };
    static const int menu_frames[] = { 160, 180, 200, 220, 250 };
    static const int action_frames[] = { 180, 220, 250, 280, 310, 340, 420, 500, 600 };

    char name[160];
    const bool has_action = s_action.name || !s_keys.empty();
    const char *action_name = s_action.name ? s_action.name : (s_keys.empty() ? "" : s_keys.front().name);

    if (s_level1_play && one_of(frame, level1_frames)) {
        snprintf(name, sizeof(name), "%s_level1_frame%d.bmp", BUILD_TAG, frame);
        screenshot_save(name);
    }
    if (s_menu.name && !has_action && one_of(frame, menu_frames)) {
        snprintf(name, sizeof(name), "%s_%s_frame%d.bmp", BUILD_TAG, s_menu.name, frame);
        screenshot_save(name);
    }
    if (!s_level1_play && has_action && one_of(frame, action_frames)) {
        snprintf(name, sizeof(name), "%s_%s_%s_frame%d.bmp", BUILD_TAG, s_menu.name ? s_menu.name : "menu", action_name,
                 frame);
        screenshot_save(name);
    }
    if (s_screenshot_interval > 0 &&
        (frame == 30 || frame == 60 || frame == 80 || (frame >= 100 && frame % s_screenshot_interval == 0))) {
        snprintf(name, sizeof(name), "%s_frame%d.bmp", BUILD_TAG, frame);
        screenshot_save(name);
        snprintf(name, sizeof(name), "screenshot_frame%d.bmp", frame);
        screenshot_save(name);
    }
}

}  // namespace

bool test_harness_parse_arg(int &i, int argc, char **argv) {
    const char *arg = argv[i];
    const bool has_value = i + 1 < argc;
    if (strcmp(arg, "--frames") == 0 && has_value) s_max_frames = atoi(argv[++i]);
    else if (strcmp(arg, "--screenshot-interval") == 0 && has_value) s_screenshot_interval = atoi(argv[++i]);
    else if ((strcmp(arg, "--tap-frame") == 0 || strcmp(arg, "--tap") == 0) && has_value) s_tap_frame = atoi(argv[++i]);
    else if (strcmp(arg, "--menu") == 0 && has_value) select_menu(argv[++i]);
    else if (strcmp(arg, "--action") == 0 && has_value) select_action(argv[++i]);
    else return false;
    return true;
}

void test_harness_announce(void) {
    if (s_max_frames > 0) printf("[+] Running with frame limit: %d frames\n", s_max_frames);
    if (s_tap_frame > 0) printf("[+] Scheduled simulated tap at frame: %d\n", s_tap_frame);
    if (s_menu.name) {
        printf("[+] Scheduled simulated menu click on '%s' at frame %d (%0.1f, %0.1f)\n", s_menu.name, s_menu.frame,
               s_menu.x, s_menu.y);
    }
}

bool test_harness_frame_limit_reached(int frame) {
    if (s_max_frames <= 0 || frame <= s_max_frames) return false;
    if (g_debug_mode) printf("[+] Reached max frames limit (%d). Exiting...\n", s_max_frames);
    return true;
}

void test_harness_after_frame(Engine &engine, int frame) {
    if (s_tap_frame > 0 && frame == s_tap_frame) {
        printf("[+] Frame %d: Simulating Tap/Click on screen (640, 650)...\n", frame);
        engine_mouse_button(engine, 640.0f, 650.0f, true);
        engine_mouse_button(engine, 640.0f, 650.0f, false);
        engine_send_key(engine, AKEYCODE_BUTTON_A, true);
        engine_send_key(engine, AKEYCODE_BUTTON_A, false);
    }
    run_click(engine, s_menu, frame);
    run_click(engine, s_action, frame);
    for (const KeyPress &key : s_keys) run_key(engine, key, frame);
    if (s_level1_play) {
        for (const KeyPress &key : kLevel1Script) run_key(engine, key, frame);
    }
    take_screenshots(frame);
}
