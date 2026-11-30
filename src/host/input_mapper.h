#pragma once
/* Turns SDL keyboard, mouse, wheel and gamepad events into engine input. */

#include <SDL2/SDL.h>
#include "engine_api.h"

/* Opens the first connected game controller. */
void input_open_controller(void);
void input_close_controller(void);

void input_handle_event(Engine &engine, const SDL_Event &event);

/* Call once per frame: releases the keys pulsed by the mouse wheel. */
void input_update(Engine &engine);
