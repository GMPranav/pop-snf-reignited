/* config.ini: defaults, round trip, friendly bind names and clamping. */
#include "config.h"
#include "test_util.h"

#include <stdio.h>
#include <string.h>

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    CHECK(f != nullptr);
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

int main(void) {
    remove("missing.ini");
    GameConfig defaults;
    CHECK(!defaults.load("missing.ini"));
    CHECK(defaults.width == 1280 && defaults.height == 720);
    CHECK(strcmp(defaults.language, "en") == 0);
    CHECK(defaults.key_attack == SDL_SCANCODE_L);

    GameConfig saved = defaults;
    saved.width = 2560;
    saved.height = 1440;
    saved.fullscreen = true;
    saved.vsync = false;
    saved.fps_limit = 144;
    saved.msaa = 4;
    saved.mod_clean_shop = false;
    saved.key_jump = MOUSE_BIND_WHEEL_UP;
    saved.key_sec_attack = SDL_SCANCODE_K;
    saved.pad_attack = PAD_BIND_RT;
    snprintf(saved.language, sizeof(saved.language), "fr");
    CHECK(saved.save("roundtrip.ini"));

    GameConfig loaded;
    CHECK(loaded.load("roundtrip.ini"));
    CHECK(loaded.width == 2560 && loaded.height == 1440);
    CHECK(loaded.fullscreen && !loaded.vsync);
    CHECK(loaded.fps_limit == 144 && loaded.msaa == 4);
    CHECK(!loaded.mod_clean_shop && loaded.mod_clean_main_menu);
    CHECK(loaded.key_jump == MOUSE_BIND_WHEEL_UP);
    CHECK(loaded.key_sec_attack == SDL_SCANCODE_K);
    CHECK(loaded.pad_attack == PAD_BIND_RT);
    CHECK(strcmp(loaded.language, "fr") == 0);

    write_file("names.ini",
               "[Game]\nLanguage = DE ; comment\n"
               "[Graphics]\nWidth = 10\nHeight = 10\nMSAA = 99\nAnisotropic = 0\nFPSLimit = 9999\nPresentDelayMs = -3\n"
               "[Keyboard]\nKeyAttack = Mouse Left\nKeyJump = Wheel Down\nKeyRoll = Space\nKeyBlock = nonsense\n"
               "[Gamepad]\nPadAttack = LT\nPadJump = RB\nPadRoll = None\n");
    GameConfig named;
    CHECK(named.load("names.ini"));
    CHECK(strcmp(named.language, "de") == 0);
    CHECK(named.width == 1280 && named.height == 720);
    CHECK(named.msaa == 16 && named.anisotropic == 1 && named.fps_limit == 360);
    CHECK(named.present_delay_ms == 0.0f);
    CHECK(named.key_attack == MOUSE_BIND_LMB);
    CHECK(named.key_jump == MOUSE_BIND_WHEEL_DOWN);
    CHECK(named.key_roll == SDL_SCANCODE_SPACE);
    CHECK(named.key_block == 0);
    CHECK(named.pad_attack == PAD_BIND_LT);
    CHECK(named.pad_jump == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    CHECK(named.pad_roll == -1);

    CHECK(strcmp(get_bind_name(0), "None") == 0);
    CHECK(strcmp(get_bind_name(MOUSE_BIND_X1), "Mouse 4") == 0);
    CHECK(strcmp(get_pad_name(PAD_BIND_LT), "LT / L2") == 0);
    CHECK(strcmp(get_pad_name(-1), "None") == 0);

    remove("roundtrip.ini");
    remove("names.ini");
    return test_result();
}
