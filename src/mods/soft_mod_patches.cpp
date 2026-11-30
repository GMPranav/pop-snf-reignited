#include "soft_mod_patches.h"
#include "runtime/guest_memory_map.h"

static constexpr uint32_t ARM_NOP   = 0xE1A00000u;
static constexpr uint32_t ARM_BX_LR = 0xE12FFF1Eu;

static void add_clean_shop_patches(std::vector<GuestPatch> &patches, const elf32_image_t *img, uint32_t module_base) {
    // 1. fnShowShop: the "Need more coins" pack popup
    patches.push_back({ "shop: coin pack popup", "_ZN13aiStoreAndInv10fnShowShopEv", 0,
                        arm_words({ 0xE92D47F0 }), arm_words({ ARM_BX_LR }) });
    // 2. Offer wall ads
    patches.push_back({ "shop: offer ads", "_ZN12aiShopPrices14onShowOfferAdsEiPKN4S3DX10AIVariableEPS1_", 0,
                        arm_words({ 0xE59F30C0 }), arm_words({ ARM_BX_LR }) });
    // 3. Ad confirmation check in MainAI::onShowConfirmation: conditional bne -> unconditional branch
    patches.push_back({ "shop: ad confirmation", "_ZN6MainAI18onShowConfirmationEiPKN4S3DX10AIVariableEPS1_", 0x90,
                        arm_words({ 0x1A00003A }), arm_words({ 0xEA00003A }) });
    // 4. Ad prompt when leaving the store: conditional beq -> unconditional branch
    patches.push_back({ "shop: ad on leaving", "_ZN13aiStoreAndInv12fnLeaveStoreEv", 0x2D0,
                        arm_words({ 0x0A000013 }), arm_words({ 0xEA000013 }) });

    // 5. Remove the "Coins" purchase item from all shop tabs (Weapons, Supplies, Combos, Bundles).
    // (a) The default serialized store string, so new games and resets never contain "Coins:"
    patches.push_back({ "shop: default store list", nullptr, 0x0092C284,
        c_string_bytes("Coins:Weapon4:Weapon5:Weapon6-Coins:HealthPotion:RevivePotion:LifeUpgrade-"
                       "Coins:ComboLow3:ComboMid3:ComboHigh3-Coins:Bundle1:Bundle2:Bundle3"),
        c_string_bytes("Weapon4:Weapon5:Weapon6-HealthPotion:RevivePotion:LifeUpgrade-"
                       "ComboLow3:ComboMid3:ComboHigh3-Bundle1:Bundle2:Bundle3") });

    // (b) aiStoreAndInv::onInit: sanitize sStoreList of existing saves before it is split into tStoreItemList and
    // turned into 3D meshes: `strb r8, [sp, #0x2d0]` becomes `bl strip_coins` (the helper executes the strb).
    const char *on_init = "_ZN13aiStoreAndInv6onInitEiPKN4S3DX10AIVariableEPS1_";
    const uint32_t on_init_site = (elf32_lookup_symbol(img, on_init) & ~1u) + 0x578;
    patches.push_back({ "shop: sanitize saved store list", on_init, 0x578, arm_words({ 0xE5CD82D0 }),
                        arm_words({ arm_encode_bl(on_init_site, GUEST_CAVE_STRIP_COINS_ADDR) }) });

    // (c) fnInitCategoryTable: filter "Coins:" out of each category through the filter_coins helper
    const char *init_table = "_ZN13aiStoreAndInv19fnInitCategoryTableEv";
    const uint32_t init_table_addr = elf32_lookup_symbol(img, init_table) & ~1u;
    struct Category {
        const char *name;
        uint32_t call_offset;
        uint32_t skip_offset;
        uint32_t original_branch;
    };
    const Category categories[] = {
        { "shop: weapons tab",  0x78C, 0x894, 0x0A000039 },
        { "shop: supplies tab", 0x8BC, 0x9C4, 0x0A000039 },
        { "shop: combos tab",   0x9EC, 0xAF4, 0x0A000039 },
        { "shop: bundles tab",  0xB20, 0x098, 0x0AFFFD55 },
    };
    for (const Category &c : categories) {
        const uint32_t call_pc = init_table_addr + c.call_offset;
        const uint32_t skip_pc = init_table_addr + c.skip_offset;
        patches.push_back({ c.name, init_table, c.call_offset,
            arm_words({ 0xE3570003, 0xE58DA034, 0x05DD3034, 0x0A000001, 0xE2973000, 0x13A03001, 0xE3530000, c.original_branch }),
            arm_words({ arm_encode_bl(call_pc, GUEST_CAVE_FILTER_COINS_ADDR),
                        0xE35A0000,                                   // cmp sl, #0
                        0x15DA3000,                                   // ldrbne r3, [sl]
                        0x03A03000,                                   // moveq r3, #0
                        0xE3530000,                                   // cmp r3, #0
                        arm_encode_beq(call_pc + 0x14, skip_pc),      // beq <skip_target>
                        ARM_NOP,
                        ARM_NOP }) });
    }

    // 6. Default shop item = item 0 on every tab. Item 0 used to be "Coins", so fnResetShopMenu selected item 1:
    // it computes defaultIndex = (itemCount - 1.0f) with vsub.f32 and, if that is > 0, overwrites it with 1.0f.
    // Zero the subtraction (vsub.f32 sX, sX, sX) and NOP the overwrite.
    patches.push_back({ "shop: default weapon", nullptr, 0x002DD1F4, arm_words({ 0xEE377A48 }), arm_words({ 0xEE377A47 }) });
    patches.push_back({ "shop: default potion", nullptr, 0x002DD51C, arm_words({ 0xEE777AC8 }), arm_words({ 0xEE777AE7 }) });
    patches.push_back({ "shop: default combo",  nullptr, 0x002DD7F4, arm_words({ 0xEE777AC8 }), arm_words({ 0xEE777AE7 }) });
    for (uint32_t offset : { 0x002DD234u, 0x002DD558u, 0x002DD834u }) {
        patches.push_back({ "shop: keep default index", nullptr, offset, arm_words({ 0xCD8D8A21 }), arm_words({ ARM_NOP }) });
    }
    (void)module_base;
}

static void add_clean_social_patches(std::vector<GuestPatch> &patches) {
    // Neutralize the Facebook wall post and social API callbacks in MainAI, aiPlugin and aiLeaderboards
    struct Callback {
        const char *symbol;
        uint32_t original;
    };
    const Callback callbacks[] = {
        { "_ZN6MainAI12onFBWallPostEiPKN4S3DX10AIVariableEPS1_",          0xE92D4FF0 },
        { "_ZN8aiPlugin12onFBWallPostEiPKN4S3DX10AIVariableEPS1_",        0xE92D4FF0 },
        { "_ZN6MainAI17onInviteFBFriendsEiPKN4S3DX10AIVariableEPS1_",     0xE92D45F0 },
        { "_ZN8aiPlugin10onFBInviteEiPKN4S3DX10AIVariableEPS1_",          0xE92D47F0 },
        { "_ZN6MainAI15onConnectedToFBEiPKN4S3DX10AIVariableEPS1_",       0xE92D45F0 },
        { "_ZN8aiPlugin11onFBConnectEiPKN4S3DX10AIVariableEPS1_",         0xE92D40F0 },
        { "_ZN8aiPlugin12onFBAddScoreEiPKN4S3DX10AIVariableEPS1_",        0xE92D40F0 },
        { "_ZN8aiPlugin14onFBScoresListEiPKN4S3DX10AIVariableEPS1_",      0xE92D47F0 },
        { "_ZN6MainAI13onShowFriendsEiPKN4S3DX10AIVariableEPS1_",         0xE92D41F0 },
        { "_ZN14aiLeaderboards13onShowFriendsEiPKN4S3DX10AIVariableEPS1_", 0xE92D4FF0 },
        { "_ZN14aiLeaderboards13onHideFriendsEiPKN4S3DX10AIVariableEPS1_", 0xE92D4FF0 },
    };
    for (const Callback &c : callbacks) {
        patches.push_back({ "social callback", c.symbol, 0, arm_words({ c.original }), arm_words({ ARM_BX_LR }) });
    }
}

std::vector<GuestPatch> soft_mod_patch_table(const soft_mods_config_t &config, const elf32_image_t *img,
                                             uint32_t module_base) {
    std::vector<GuestPatch> patches;
    if (config.clean_shop) add_clean_shop_patches(patches, img, module_base);
    if (config.clean_level_complete) add_clean_social_patches(patches);
    return patches;
}
