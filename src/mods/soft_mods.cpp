#include "soft_mods.h"
#include "soft_mod_patches.h"
#include "hud_tree.h"
#include "potion_counter.h"
#include "common/resources.h"
#include "engine/engine_layout.h"
#include "runtime/guest_memory_map.h"

#include <cstdio>
#include <cstring>
#include <string>

static soft_mods_config_t s_config = {
    true, // clean_main_menu enabled by default
    true, // clean_shop enabled by default
    true, // clean_level_complete enabled by default
    true  // clean_touch_hud enabled by default
};

void soft_mods_init(const soft_mods_config_t *cfg) {
    if (cfg) {
        s_config = *cfg;
    }
}

// ---------------------------------------------------------------------------
// Injected ARM routines (Clean Shop). They count their matches at the cave counter addresses.
// ---------------------------------------------------------------------------

// Removes every "Coins:" from the string in r0, in place, then executes the instruction it replaced
static const uint32_t s_strip_coins_code[] = {
    0xE92D500F, // push {r0-r3, ip, lr}
    0xE3500000, // cmp r0, #0
    0x0A000018, // beq exit_pop (0x70)
    0xE1A01000, // mov r1, r0          ; src = s
    0xE1A02000, // mov r2, r0          ; dst = s
    // loop:
    0xE5D13000, // ldrb r3, [r1]        ; r3 = *src
    0xE3530000, // cmp r3, #0
    0x0A000012, // beq null_term (0x6c)
    0xE591C000, // ldr ip, [r1]
    0xE3063F43, // movw r3, #0x6f43
    0xE3463E69, // movt r3, #0x6e69     ; r3 = 0x6E696F43 ("Coin")
    0xE15C0003, // cmp ip, r3
    0x1A00000A, // bne copy_byte (0x60)
    0xE1D1C0B4, // ldrh ip, [r1, #4]
    0xE3033A73, // movw r3, #0x3a73     ; r3 = 0x3A73 ("s:")
    0xE15C0003, // cmp ip, r3
    0x1A000006, // bne copy_byte (0x60)
    0xE2811006, // add r1, r1, #6       ; skip "Coins:"
    0xE3003100, // movw r3, #0x0100
    0xE3403004, // movt r3, #0x0004     ; r3 = GUEST_CAVE_STRIP_COUNT_ADDR
    0xE593C000, // ldr ip, [r3]
    0xE28CC001, // add ip, ip, #1
    0xE583C000, // str ip, [r3]         ; strip_match_count++
    0xEAFFFFEC, // b loop (0x14)
    // copy_byte:
    0xE4D13001, // ldrb r3, [r1], #1
    0xE4C23001, // strb r3, [r2], #1
    0xEAFFFFE9, // b loop (0x14)
    // null_term:
    0xE5C23000, // strb r3, [r2]        ; *dst = '\0'
    // exit_pop:
    0xE8BD500F, // pop {r0-r3, ip, lr}
    0xE5CD82D0, // strb r8, [sp, #0x2d0] ; execute replaced instruction
    0xE12FFF1E  // bx lr
};
static_assert(GUEST_CAVE_STRIP_COUNT_ADDR == 0x00040100u, "update the movw/movt pair in s_strip_coins_code");
static_assert(sizeof(s_strip_coins_code) <= GUEST_CAVE_SIZE, "strip_coins does not fit its cave");

// Advances sl past a leading "Coins:"
static const uint32_t s_filter_coins_code[] = {
    0xE35A0000, // cmp sl, #0
    0x012FFF1E, // bxeq lr
    0xE59AC000, // ldr ip, [sl]
    0xE3063F43, // movw r3, #0x6f43
    0xE3463E69, // movt r3, #0x6e69  ; r3 = 0x6E696F43 ("Coin")
    0xE15C0003, // cmp ip, r3
    0x112FFF1E, // bxne lr
    0xE1DAC0B4, // ldrh ip, [sl, #4]
    0xE3033A73, // movw r3, #0x3a73  ; r3 = 0x3A73 ("s:")
    0xE15C0003, // cmp ip, r3
    0x112FFF1E, // bxne lr
    0xE28AA006, // add sl, sl, #6
    0xE3003300, // movw r3, #0x0300
    0xE3403004, // movt r3, #0x0004  ; r3 = GUEST_CAVE_FILTER_COUNT_ADDR
    0xE593C000, // ldr ip, [r3]
    0xE28CC001, // add ip, ip, #1
    0xE583C000, // str ip, [r3]      ; match_count++
    0xE12FFF1E  // bx lr
};
static_assert(GUEST_CAVE_FILTER_COUNT_ADDR == 0x00040300u, "update the movw/movt pair in s_filter_coins_code");
static_assert(sizeof(s_filter_coins_code) <= GUEST_CAVE_SIZE, "filter_coins does not fit its cave");

static void install_routine(elf32_image_t *img, uint32_t address, const uint32_t *code, size_t size) {
    memset(img->mem + address, 0, GUEST_CAVE_SIZE);
    memcpy(img->mem + address, code, size);
}

bool soft_mods_apply_patches(elf32_image_t *img, uint32_t module_base, char *error, size_t error_size) {
    if (!img || !img->mem) return false;

    std::string reason;
    if (!guest_patches_apply(img, module_base, soft_mod_patch_table(s_config, img, module_base), &reason)) {
        if (error && error_size) snprintf(error, error_size, "%s", reason.c_str());
        return false;
    }

    if (s_config.clean_shop) {
        install_routine(img, GUEST_CAVE_STRIP_COINS_ADDR, s_strip_coins_code, sizeof(s_strip_coins_code));
        install_routine(img, GUEST_CAVE_FILTER_COINS_ADDR, s_filter_coins_code, sizeof(s_filter_coins_code));
        printf("[Soft-Mods] Clean Shop code patches applied successfully.\n");
    }
    if (s_config.clean_level_complete) {
        printf("[Soft-Mods] Clean Level Complete code patches applied successfully.\n");
    }
    return true;
}

// ---------------------------------------------------------------------------
// Soft-Mod: Clean Main Menu
// Hides the mobile freemium buttons ("Get More Coins" & "Get More Games").
// ---------------------------------------------------------------------------

static void mod_clean_main_menu_apply(elf32_image_t *img, const HudTree &tree) {
    static const char *const hidden[] = { "GetMoreCoins", "GetMoreGames", "GiftThisApp" };
    static HudTree s_seen;
    static HudElementList<32> s_hide;

    if (tree != s_seen) {
        s_seen = tree;
        s_hide.clear();
        hud_tree_for_each(img, tree, [img](const char *tag, uint32_t element) {
            if (tag_contains_any(tag, hidden)) s_hide.add(img, element);
            return !s_hide.full();
        });
    }
    s_hide.clear_flags(img, HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE);
}

// ---------------------------------------------------------------------------
// Soft-Mod: Clean Shop
// Hides the "+" coin button and residual freemium overlays; the coin counter stays visible but inert.
// ---------------------------------------------------------------------------

static void report_shop_matches(const elf32_image_t *img) {
    static uint32_t s_last_strip = 0xFFFFFFFF;
    static uint32_t s_last_filter = 0xFFFFFFFF;
    const uint32_t strip = guest_u32(img, GUEST_CAVE_STRIP_COUNT_ADDR);
    const uint32_t filter = guest_u32(img, GUEST_CAVE_FILTER_COUNT_ADDR);
    if (strip != s_last_strip || filter != s_last_filter) {
        s_last_strip = strip;
        s_last_filter = filter;
        printf("[Soft-Mods] Clean Shop: strip_coins in onInit=%u matches, filter_coins in fnInitCategoryTable=%u matches.\n",
               strip, filter);
    }
}

static void mod_clean_shop_apply(elf32_image_t *img, const HudTree &tree) {
    static const char *const hidden[] = { "FreeCoins", "freecoin_container", "GetBestCoins", "CoinImage3", "Shop.Canvas",
                                          "Shop.InputBlocker", "Shop.DealFreeCoins", "POPUPHUD.PopUpConfirmation" };
    static HudTree s_seen;
    static HudElementList<32> s_hide;
    static HudElementList<32> s_non_clickable;

    report_shop_matches(img);

    if (tree != s_seen) {
        s_seen = tree;
        s_hide.clear();
        s_non_clickable.clear();
        hud_tree_for_each(img, tree, [img](const char *tag, uint32_t element) {
            if (tag_contains_any(tag, hidden)) s_hide.add(img, element);
            else if (strstr(tag, "PlayerCoins")) s_non_clickable.add(img, element);
            return !s_hide.full();
        });
    }
    s_hide.clear_flags(img, HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE);
    s_non_clickable.clear_flags(img, HUD_FLAG_ACTIVE);
}

// ---------------------------------------------------------------------------
// Soft-Mod: Clean Level Complete
// Hides the social share buttons on level completion screens and other social widgets, and closes the gap they leave
// in the Extras menu.
// ---------------------------------------------------------------------------

static void set_element_y(elf32_image_t *img, uint32_t element, float y) {
    if (hud_element_valid(img, element, 0x10)) memcpy(img->mem + element + 0x0C, &y, 4);
}

static void mod_clean_level_complete_apply(elf32_image_t *img, const HudTree &tree) {
    static const char *const hidden[] = { "Facebook", "facebook", "fb_background", "LCMainMenuFB", "freecoin_container",
                                          "FreeCoins", "Friends", "friends", "ShareButton", "ShareAchievement", "GameCenter" };
    static HudTree s_seen;
    static HudElementList<128> s_hide;
    static uint32_t s_achievements = 0, s_achievements_text = 0, s_credits = 0, s_credits_text = 0;

    if (tree != s_seen) {
        if (tree.count < 50) return; // Ignore empty / secondary player HUDs

        s_seen = tree;
        s_hide.clear();
        s_achievements = s_achievements_text = s_credits = s_credits_text = 0;

        hud_tree_for_each(img, tree, [img](const char *tag, uint32_t element) {
            const bool movable = hud_element_valid(img, element, 0x18);
            if (tag_contains_any(tag, hidden)) {
                s_hide.add(img, element);
            } else if (strstr(tag, "AchievementsText")) {
                if (movable) s_achievements_text = element;
            } else if (strstr(tag, "Achievements")) {
                if (movable) {
                    float y;
                    memcpy(&y, img->mem + element + 0x0C, 4);
                    // The Extras menu Achievements button has its initial y near 0.17
                    if (y > 0.10f && y < 0.25f) s_achievements = element;
                }
            } else if (strstr(tag, "CreditsButton")) {
                if (movable) s_credits = element;
            } else if (strstr(tag, "CreditsText")) {
                if (movable) s_credits_text = element;
            }
            return !s_hide.full();
        });
    }

    s_hide.clear_flags(img, HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE);

    // Shift Achievements and Credits up one slot in the Extras menu
    set_element_y(img, s_achievements, 0.4920f);
    set_element_y(img, s_achievements_text, 0.4906f);
    set_element_y(img, s_credits, 0.1700f);
    set_element_y(img, s_credits_text, 0.1666f);
}

// ---------------------------------------------------------------------------
// Soft-Mod: Clean Touch Controls
// Hides the on-screen touch buttons during gameplay, keeping the potion count (see potion_counter.h). Keyboard and
// gamepad controls are unaffected.
// ---------------------------------------------------------------------------

static void mod_clean_touch_hud_apply(elf32_image_t *img, const HudTree &tree) {
    static const char *const hidden[] = { "Controls.Shield", "Controls.WalkButtonBlink", "Controls.Joystick",
                                          "Controls.StickThumb", "Controls.ButtonA", "Controls.ButtonB", "RS_RT" };
    static const char *const hidden_in_small_trees[] = { "Potion", "potion", "Shield", "shield" };
    static HudTree s_seen;
    static HudElementList<32> s_hide;
    static uint32_t s_retry_frames = 0;

    // Rescan if the tree changed, OR if the controls were not found yet (HUDGesture is instantiated as a template with
    // a "Controls." prefix after the level starts). The retry is throttled so menus do not scan every frame.
    const bool changed = tree != s_seen;
    const bool retry = s_hide.count == 0 && (++s_retry_frames % 30) == 0;
    if (changed || retry) {
        s_seen = tree;
        s_hide.clear();
        const bool small = tree.count < 50;
        hud_tree_for_each(img, tree, [img, small](const char *tag, uint32_t element) {
            if (potion_counter_owns(tag)) return true;
            if (tag_contains_any(tag, hidden) || (small && tag_contains_any(tag, hidden_in_small_trees))) {
                s_hide.add(img, element);
            }
            return !s_hide.full();
        });
        if (s_hide.count > 0) {
            printf("[Soft-Mods] Clean Touch Controls: masked %u touch UI elements in HUD 0x%08X (cnt=%u).\n",
                   s_hide.count, tree.address, tree.count);
        }
    }
    s_hide.clear_flags(img, HUD_FLAG_VISIBLE | HUD_FLAG_ACTIVE);
}

// ---------------------------------------------------------------------------
// Gameplay state detection (input gating): mouse buttons act as combat keys only in active gameplay, and as pure
// pointer clicks in every menu and dialog.
// ---------------------------------------------------------------------------

static bool s_is_in_gameplay = false;

bool soft_mods_is_in_gameplay(void) {
    return s_is_in_gameplay;
}

static const char *guest_cstr(const elf32_image_t *img, uint32_t pointer_address) {
    const uint32_t str = guest_u32(img, pointer_address);
    return (str && str < img->mem_size) ? (const char*)(img->mem + str) : "";
}

// Walks ClientEngine -> Game -> AIController -> MainAI (the chain PoPSnF_LiveSplit.asl also uses). Any broken
// link means "not in gameplay" rather than keeping stale state.
static bool evaluate_gameplay_state(const elf32_image_t *img, uint32_t p0_scene) {
    if (img->module_count == 0) return false;
    const uint32_t client_engine = guest_u32(img, img->modules[0].base + ENGINE_RVA_CLIENT_ENGINE_PTR);
    if (!client_engine) return false;
    const uint32_t game = guest_u32(img, client_engine + 0x18);
    if (!game) return false;
    const uint32_t ai_controller_table = guest_u32(img, game + 0x50);
    if (!ai_controller_table) return false;
    const uint32_t ai_controller = guest_u32(img, ai_controller_table);
    if (!ai_controller) return false;
    const uint32_t ai_array = guest_u32(img, ai_controller + 0x18);
    if (!ai_array) return false;
    const uint32_t ai_list = guest_u32(img, ai_array);
    if (!ai_list) return false;
    const uint32_t main_ai = guest_u32(img, ai_list);
    if (!main_ai) return false;
    const uint32_t vars = guest_u32(img, main_ai + 0x14);
    if (!vars || (uint64_t)vars + 0x290 > img->mem_size) return false;

    const uint8_t in_main_menu = img->mem[vars + 0x0E8];          // bInMainMenu
    const char *state = guest_cstr(img, vars + 0x230);            // sCurrentState
    const char *game_state = guest_cstr(img, vars + 0x284);       // sCurrGameState
    const bool paused = p0_scene && (guest_u32(img, p0_scene + 0x4B0) & 0x10) != 0;

    const bool in_gameplay = !in_main_menu && !paused &&
        (strcmp(state, "stInGame") == 0 || strcmp(state, "InGame") == 0 || strcmp(state, "In Game") == 0 ||
         strcmp(game_state, "InGame") == 0 || strcmp(game_state, "In Game") == 0);

    static char s_last_state[32] = {0};
    static char s_last_game_state[32] = {0};
    static uint8_t s_last_main_menu = 0xFF;
    static bool s_last_paused = false;
    if (strcmp(state, s_last_state) != 0 || strcmp(game_state, s_last_game_state) != 0 ||
        in_main_menu != s_last_main_menu || paused != s_last_paused) {
        snprintf(s_last_state, sizeof(s_last_state), "%s", state);
        snprintf(s_last_game_state, sizeof(s_last_game_state), "%s", game_state);
        s_last_main_menu = in_main_menu;
        s_last_paused = paused;
        printf("[Input Gating] State: '%s', GameState: '%s' (in_main_menu=%u)%s -> mouse action keys %s\n",
               state[0] ? state : "(null)", game_state[0] ? game_state : "(null)",
               in_main_menu, paused ? " [PAUSED]" : "",
               in_gameplay ? "ENABLED (combat)" : "DISABLED (pure UI clicks)");
    }
    return in_gameplay;
}

void soft_mods_apply_hud(elf32_image_t *img, uint32_t p0_hud, uint32_t p0_scene, float screen_aspect) {
    s_is_in_gameplay = img && img->mem && evaluate_gameplay_state(img, p0_scene);

    HudTree tree;
    if (!hud_tree_read(img, p0_hud, tree)) return;

    if (s_config.clean_main_menu) mod_clean_main_menu_apply(img, tree);
    if (s_config.clean_shop) mod_clean_shop_apply(img, tree);
    if (s_config.clean_level_complete) mod_clean_level_complete_apply(img, tree);
    if (s_config.clean_touch_hud) {
        mod_clean_touch_hud_apply(img, tree);
        potion_counter_apply(img, tree, screen_aspect);
    }
}

// ---------------------------------------------------------------------------
// Texture replacements
// ---------------------------------------------------------------------------

void soft_mods_patch_compressed_texture(int level, int w, int h, int imageSize, void *data) {
    if (!data) return;

    uint8_t *d = (uint8_t*)data;

    // Title screen logo -> "Prince of Persia: Shadow and the Flame - Reignited"
    if (w == 512 && h == 256 && level == 0 && imageSize >= 131072) {
        static const uint8_t logo_signature[8] = { 0, 5, 0, 2, 0, 0, 0, 0 };
        if (memcmp(d + 0x10000, logo_signature, 8) == 0) {
            size_t size = 0;
            const unsigned char *logo = resource_load(IDR_REIGNITED_LOGO, &size);
            if (logo && size == 131072) {
                memcpy(d, logo, size);
                printf("[Reignited] Title screen logo texture patched in memory.\n");
            }
            return;
        }
    }

    if (!s_config.clean_shop) return;

    // UI_mainmenu_store.dds, level 0: 1024x1024 (256x256 blocks, 16 bytes per block)
    if (w == 1024 && h == 1024 && level == 0 && imageSize >= 1048576) {
        static const uint8_t signature1[16] = { 255, 255, 0, 0, 0, 0, 0, 0, 151, 189, 1, 106, 139, 114, 92, 214 };
        static const uint8_t signature2[16] = { 255, 255, 0, 0, 0, 0, 0, 0, 46, 246, 236, 213, 87, 170, 0, 0 };

        if (memcmp(d + 0x6b040, signature1, 16) == 0 && memcmp(d + 0xb3c50, signature2, 16) == 0) {
            // Replace the plus button of a coin counter bar with the dark red velvet 12 blocks to its right
            auto cover_plus_button = [d](int first_bx, int first_by) {
                for (int by = first_by; by < first_by + 10; ++by) {
                    for (int bx = first_bx; bx < first_bx + 10; ++bx) {
                        memcpy(d + (by * 256 + bx) * 16, d + (by * 256 + bx + 12) * 16, 16);
                    }
                }
            };
            cover_plus_button(4, 107);    // standard coin counter
            cover_plus_button(197, 179);  // highlighted coin counter
            printf("[Soft-Mods] UI_mainmenu_store.dds Clean Shop texture patch applied.\n");
        }
    }
}
