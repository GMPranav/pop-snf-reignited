#pragma once
/* The binary patches behind the soft-mods (separate from soft_mods.h, which C code includes). */

#include <vector>
#include "soft_mods.h"
#include "engine/guest_patch.h"

/* The patches the enabled soft-mods need. img/module_base are used to encode branches into the injected routines. */
std::vector<GuestPatch> soft_mod_patch_table(const soft_mods_config_t &config, const elf32_image_t *img,
                                             uint32_t module_base);
