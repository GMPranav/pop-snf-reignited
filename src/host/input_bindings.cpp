#include "input_bindings.h"

namespace {
struct ActionBinding {
    int keycode;
    int GameConfig::*primary;
    int GameConfig::*secondary;
    int GameConfig::*pad;
};

const ActionBinding kActions[] = {
    { AKEYCODE_DPAD_UP,      &GameConfig::key_up,     &GameConfig::key_sec_up,     &GameConfig::pad_up },
    { AKEYCODE_DPAD_DOWN,    &GameConfig::key_down,   &GameConfig::key_sec_down,   &GameConfig::pad_down },
    { AKEYCODE_DPAD_LEFT,    &GameConfig::key_left,   &GameConfig::key_sec_left,   &GameConfig::pad_left },
    { AKEYCODE_DPAD_RIGHT,   &GameConfig::key_right,  &GameConfig::key_sec_right,  &GameConfig::pad_right },
    { AKEYCODE_BUTTON_Y,     &GameConfig::key_attack, &GameConfig::key_sec_attack, &GameConfig::pad_attack },
    { AKEYCODE_BUTTON_X,     &GameConfig::key_jump,   &GameConfig::key_sec_jump,   &GameConfig::pad_jump },
    { AKEYCODE_DPAD_CENTER,  &GameConfig::key_roll,   &GameConfig::key_sec_roll,   &GameConfig::pad_roll },
    { AKEYCODE_BUTTON_L1,    &GameConfig::key_block,  &GameConfig::key_sec_block,  &GameConfig::pad_block },
    { AKEYCODE_BUTTON_R1,    &GameConfig::key_potion, &GameConfig::key_sec_potion, &GameConfig::pad_potion },
    { AKEYCODE_BACK,         &GameConfig::key_back,   &GameConfig::key_sec_back,   &GameConfig::pad_back },
    { AKEYCODE_BUTTON_START, &GameConfig::key_pause,  &GameConfig::key_sec_pause,  &GameConfig::pad_pause },
};
}

int action_for_bind(const GameConfig &config, int bind) {
    if (bind <= 0) return AKEYCODE_NONE; /* 0 = unbound */
    for (const ActionBinding &a : kActions) {
        if (bind == config.*a.primary || bind == config.*a.secondary) return a.keycode;
    }
    return AKEYCODE_NONE;
}

int action_for_pad_button(const GameConfig &config, int button) {
    if (button < 0) return AKEYCODE_NONE;
    for (const ActionBinding &a : kActions) {
        if (button == config.*a.pad) return a.keycode;
    }
    return AKEYCODE_NONE;
}
