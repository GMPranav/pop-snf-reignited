#ifndef SOFT_MODS_H
#define SOFT_MODS_H
/* Optional, non-destructive changes to the presentation and menus, applied to the running engine. */

#include <stdbool.h>
#include <stdint.h>
#include "elf32/elf32_loader.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool clean_main_menu;      // Hide "Get More Coins" & "Get More Games" mobile promo UI
    bool clean_shop;           // Hide "+" coin button & suppress freemium popups in shop
    bool clean_level_complete; // Hide Facebook & social share buttons from level end screen
    bool clean_touch_hud;      // Hide on-screen touch buttons, showing the potion count under the coin counter
} soft_mods_config_t;

// Initialize the soft-mods subsystem with the active configuration
void soft_mods_init(const soft_mods_config_t *cfg);

// Apply guest memory patches once after ELF loading. Returns false, writing nothing and describing the problem in
// error[error_size], if a patch site does not hold the expected original instructions.
bool soft_mods_apply_patches(elf32_image_t *img, uint32_t module_base, char *error, size_t error_size);

// Per frame: evaluate the gameplay state and apply the HUD soft-mods when player 0 exists. screen_aspect is the
// width / height of the rendered image.
void soft_mods_apply_hud(elf32_image_t *img, uint32_t p0_hud, uint32_t p0_scene, float screen_aspect);

// Patch a compressed texture upload in place (title logo; shop texture when Clean Shop is enabled)
void soft_mods_patch_compressed_texture(int level, int w, int h, int imageSize, void *data);

// Returns true if the game is currently in active gameplay (in-game level with controls active and unpaused)
bool soft_mods_is_in_gameplay(void);

#ifdef __cplusplus
}
#endif

#endif // SOFT_MODS_H
