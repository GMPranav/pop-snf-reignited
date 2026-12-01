#pragma once
/*
 * Part of Clean Touch Controls: the remaining healing potions, shown under the coin counter. Two of the hidden touch
 * buttons are restyled for it, so the game still updates the number and hides it whenever it hides its controls.
 */
#include "elf32/elf32_loader.h"
#include "hud_tree.h"

/* True for the HUD elements the counter takes over, which therefore must not be hidden with the other buttons */
bool potion_counter_owns(const char *tag);

/* Per frame. screen_aspect is width / height of the rendered image. */
void potion_counter_apply(elf32_image_t *img, const HudTree &tree, float screen_aspect);
