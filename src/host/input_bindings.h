#pragma once
/*
 * The single table that maps the configurable game actions to the Android keycodes the engine understands.
 * Keyboard, mouse, wheel and gamepad input all go through it. No SDL window or engine dependency (unit tested).
 */
#include "config.h"

/* Android KeyEvent keycodes, annotated with what the engine does with them during gameplay */
enum AndroidKeyCode {
    AKEYCODE_NONE          = 0,
    AKEYCODE_BACK          = 4,    /* Back / Cancel */
    AKEYCODE_DPAD_UP       = 19,
    AKEYCODE_DPAD_DOWN     = 20,
    AKEYCODE_DPAD_LEFT     = 21,
    AKEYCODE_DPAD_RIGHT    = 22,
    AKEYCODE_DPAD_CENTER   = 23,   /* Roll / interact / menu confirm */
    AKEYCODE_BUTTON_A      = 96,   /* Confirm / tutorial dismiss */
    AKEYCODE_BUTTON_X      = 99,   /* Jump */
    AKEYCODE_BUTTON_Y      = 100,  /* Attack (menus: store) */
    AKEYCODE_BUTTON_L1     = 102,  /* Stealth walk / block (menus: previous tab) */
    AKEYCODE_BUTTON_R1     = 103,  /* Healing potion (menus: next tab) */
    AKEYCODE_BUTTON_START  = 108,  /* Pause */
};

/* Keycode of the action bound to a keyboard scancode or mouse bind (primary or secondary), else AKEYCODE_NONE.
 * If several actions share a bind the first in table order wins. */
int action_for_bind(const GameConfig &config, int bind);

/* Same for a gamepad button or PAD_BIND_LT / PAD_BIND_RT */
int action_for_pad_button(const GameConfig &config, int button);
