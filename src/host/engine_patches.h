#pragma once
/* The patches the port needs in order to run at all (optional visual changes are in mods/soft_mods). */

#include <string>
#include <vector>
#include "engine/guest_patch.h"

std::vector<GuestPatch> engine_patch_table(int render_width, int render_height);

/* Verifies and applies the table; false (with a description) if the binary is not what was expected. */
bool engine_apply_patches(elf32_image_t *img, uint32_t module_base, int render_width, int render_height,
                          std::string *error);
