#include "engine_patches.h"
#include "log.h"

#include <stdio.h>

static constexpr uint32_t ARM_NOP   = 0xE1A00000u;
static constexpr uint32_t ARM_BX_LR = 0xE12FFF1Eu;

std::vector<GuestPatch> engine_patch_table(int render_width, int render_height) {
    const uint32_t w = (uint32_t)render_width;
    const uint32_t h = (uint32_t)render_height;
    // movw r3, #imm16: 0xE3000000 | (imm4 << 16) | (Rd << 12) | imm12, where imm16 = imm4:imm12
    const uint32_t movw_r3_w = 0xE3003000u | ((w & 0xF000u) << 4) | (w & 0x0FFFu);
    const uint32_t movw_r3_h = 0xE3003000u | ((h & 0xF000u) << 4) | (h & 0x0FFFu);

    return {
        // The 5 control tutorial popups that re-trigger the settings screen
        { "tutorial popup 1", nullptr, 0x001B1CE0, arm_words({ 0xEBFFC748 }), arm_words({ ARM_NOP }) },
        { "tutorial popup 2", nullptr, 0x002019E8, arm_words({ 0xEBFE8806 }), arm_words({ ARM_NOP }) },
        { "tutorial popup 3", nullptr, 0x00201D0C, arm_words({ 0xEBFE873D }), arm_words({ ARM_NOP }) },
        { "tutorial popup 4", nullptr, 0x00201EBC, arm_words({ 0xEBFE86D1 }), arm_words({ ARM_NOP }) },
        { "tutorial popup 5", nullptr, 0x00201F94, arm_words({ 0xEBFE869B }), arm_words({ ARM_NOP }) },

        // User event hook: return immediately
        { "user event hook", "S3DClient_InstallCurrentUserEventHook", 0,
          arm_words({ 0xE92D41F0 }), arm_words({ ARM_BX_LR }) },

        // GFXDevice_Window_Android_GetDefaultDisplayInfo: report the configured resolution (r0/r1/r2 = out pointers)
        { "display info", nullptr, 0x007FDA90,
          arm_words({ 0xE92D4FF0, 0xED2D8B02, 0xE24DD014, 0xE1A06000, 0xE1A07001, 0xE1A0A002, 0xE3A05000, 0xE58D500C }),
          arm_words({ movw_r3_w,       // movw r3, #width
                      0xE1C030B0u,     // strh r3, [r0]
                      movw_r3_h,       // movw r3, #height
                      0xE1C130B0u,     // strh r3, [r1]
                      0xE3A030A0u,     // mov  r3, #160   (dpi)
                      0xE1C230B0u,     // strh r3, [r2]
                      0xE3A00001u,     // mov  r0, #1     (success)
                      ARM_BX_LR }) },

        // Thread::CreateThread: no background threads, which also selects the synchronous loaders
        { "worker threads", "_ZN7Pandora10EngineCore6Thread12CreateThreadEv", 0,
          arm_words({ 0xE92D4030, 0xE3A03000, 0xE1A04000, 0xE24DD024 }),
          arm_words({ 0xE3A01000u,     // mov  r1, #0
                      0xE5C01004u,     // strb r1, [r0, #4] (IsRunning = false)
                      0xE3A00000u,     // mov  r0, #0       (return 0)
                      ARM_BX_LR }) },

        // GFXParticleSystemUpdater::PushParticleSystem returns without updating when threads are disabled, freezing
        // particle effects on frame 0. Tail-call GFXParticleSystemInstance::UpdateParticles (0x7A33F4) instead, so
        // every particle system animates synchronously on the render thread.
        { "synchronous particles", nullptr, 0x007A5C4C,
          arm_words({ 0xE92D4FF0, 0xE24DD00C, 0xE1A04000, 0xE1A08001, 0xE1A06002, 0xE1A07003, 0xEBFF22BC }),
          arm_words({ 0xE92D4010u,     // push {r4, lr}
                      0xE1A00001u,     // mov  r0, r1       (instance)
                      0xE1A01002u,     // mov  r1, r2       (dt)
                      0xE3A02000u,     // mov  r2, #0
                      0xEBFFF5E4u,     // bl   0x7a33f4     (UpdateParticles)
                      0xE3A00001u,     // mov  r0, #1
                      0xE8BD8010u }) }, // pop {r4, pc}

        // HUDTree::SortElementsByZOrderFunc (0x610BA8) is not patched: wrap_qsort implements it natively
        // (bridge/libc_comparators.c).
    };
}

bool engine_apply_patches(elf32_image_t *img, uint32_t module_base, int render_width, int render_height,
                          std::string *error) {
    const std::vector<GuestPatch> patches = engine_patch_table(render_width, render_height);
    if (!guest_patches_apply(img, module_base, patches, error)) return false;
    if (g_debug_mode) {
        for (const GuestPatch &patch : patches) printf("[+] Applied engine patch: %s\n", patch.name);
    }
    return true;
}
