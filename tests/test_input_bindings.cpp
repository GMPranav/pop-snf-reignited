/* The one table that turns keyboard, mouse and gamepad binds into engine keycodes. */
#include "host/input_bindings.h"
#include "test_util.h"

int main(void) {
    GameConfig config; /* defaults */

    CHECK(action_for_bind(config, SDL_SCANCODE_W) == AKEYCODE_DPAD_UP);
    CHECK(action_for_bind(config, SDL_SCANCODE_DOWN) == AKEYCODE_DPAD_DOWN); /* secondary */
    CHECK(action_for_bind(config, SDL_SCANCODE_L) == AKEYCODE_BUTTON_Y);      /* attack */
    CHECK(action_for_bind(config, SDL_SCANCODE_J) == AKEYCODE_BUTTON_X);      /* jump */
    CHECK(action_for_bind(config, SDL_SCANCODE_SPACE) == AKEYCODE_BUTTON_X);
    CHECK(action_for_bind(config, SDL_SCANCODE_RETURN) == AKEYCODE_DPAD_CENTER); /* roll */
    CHECK(action_for_bind(config, SDL_SCANCODE_Q) == AKEYCODE_BUTTON_L1);     /* block */
    CHECK(action_for_bind(config, SDL_SCANCODE_E) == AKEYCODE_BUTTON_R1);     /* potion */
    CHECK(action_for_bind(config, SDL_SCANCODE_ESCAPE) == AKEYCODE_BACK);
    CHECK(action_for_bind(config, SDL_SCANCODE_P) == AKEYCODE_BUTTON_START);
    CHECK(action_for_bind(config, SDL_SCANCODE_F12) == AKEYCODE_NONE);
    CHECK(action_for_bind(config, 0) == AKEYCODE_NONE);                       /* unbound slots match nothing */
    CHECK(action_for_bind(config, MOUSE_BIND_LMB) == AKEYCODE_NONE);

    config.key_attack = MOUSE_BIND_LMB;
    CHECK(action_for_bind(config, MOUSE_BIND_LMB) == AKEYCODE_BUTTON_Y);
    config.key_potion = SDL_SCANCODE_W; /* shared with Move Up: the first action wins */
    CHECK(action_for_bind(config, SDL_SCANCODE_W) == AKEYCODE_DPAD_UP);

    CHECK(action_for_pad_button(config, SDL_CONTROLLER_BUTTON_X) == AKEYCODE_BUTTON_Y);
    CHECK(action_for_pad_button(config, SDL_CONTROLLER_BUTTON_A) == AKEYCODE_BUTTON_X);
    CHECK(action_for_pad_button(config, SDL_CONTROLLER_BUTTON_B) == AKEYCODE_DPAD_CENTER);
    CHECK(action_for_pad_button(config, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) == AKEYCODE_BUTTON_L1);
    CHECK(action_for_pad_button(config, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) == AKEYCODE_BUTTON_R1);
    CHECK(action_for_pad_button(config, PAD_BIND_LT) == AKEYCODE_NONE);
    config.pad_attack = -1;
    CHECK(action_for_pad_button(config, -1) == AKEYCODE_NONE);

    return test_result();
}
