#include "engine_state.h"
#include "frame_pacing.h"
#include "log.h"
#include "perf_profiler.h"
#include "video.h"
#include "win32_platform.h"
#include "config.h"
#include "bridge/bridge_gles.h"
#include "bridge/bridge_libc.h"
#include "engine/engine_layout.h"
#include "runtime/guest_memory_map.h"

#include <stdio.h>
#include <string.h>

template <typename T>
static T guest_read(const elf32_image_t *img, uint32_t addr) {
    T value{};
    if (addr && (uint64_t)addr + sizeof(T) <= img->mem_size) memcpy(&value, img->mem + addr, sizeof(T));
    return value;
}

static void guest_write32(elf32_image_t *img, uint32_t addr, uint32_t value) {
    if (addr && (uint64_t)addr + 4 <= img->mem_size) memcpy(img->mem + addr, &value, 4);
}

EngineSnapshot engine_read_snapshot(Engine &engine) {
    const elf32_image_t *img = engine.img;
    auto u32 = [img](uint32_t addr) { return guest_read<uint32_t>(img, addr); };
    auto u8 = [img](uint32_t addr) { return guest_read<uint8_t>(img, addr); };

    EngineSnapshot s;
    s.client_engine = u32(engine.base + ENGINE_RVA_CLIENT_ENGINE_PTR);
    if (s.client_engine) {
        s.ce_state = u32(s.client_engine);
        s.ce_p68 = u8(s.client_engine + 0x68);
        s.ce_p69 = u8(s.client_engine + 0x69);
        s.game = u32(s.client_engine + 0x18);
    }
    if (s.game) {
        s.game_run = u8(s.game + 0x10);
        s.opt_render = u32(s.game + (0x19 + 0x6a) * 4);
        s.game_players = u32(s.game + 0x60);
        uint32_t players = u32(s.game + 0x68);
        if (players) s.p0 = u32(players);
    }
    if (s.p0) {
        s.p0_flags = u32(s.p0 + 8);
        s.p0_camera = u32(s.p0 + 0x24);
        s.p0_hud = u32(s.p0 + 0x28);
        s.p0_scene = u32(s.p0 + 0x2c);
        s.p0_8d = u8(s.p0 + 0x8d);
        s.p0_8e = u8(s.p0 + 0x8e);
        s.p0_view_w = guest_read<float>(img, s.p0 + 0x84);
        s.p0_view_h = guest_read<float>(img, s.p0 + 0x88);
    }
    uint32_t renderer = u32(engine.base + ENGINE_RVA_KERNEL + 0x8c);
    uint32_t hud_manager = renderer ? u32(renderer + 0x18) : 0;
    s.hud_count = hud_manager ? u32(hud_manager + 0x14) : 0;
    s.gfx_driver = u32(engine.base + ENGINE_RVA_GFX_DRIVER);
    s.gfx_context = u32(engine.base + ENGINE_RVA_GFX_CONTEXT);
    s.want_swap = engine.sym.want_swap_buffers
        ? dynarmic_call(engine.host, engine.sym.want_swap_buffers, FAKE_ENV_ADDR, 0, 0, 0) : 0;
    return s;
}

/* Where in the display refresh the last swap happened */
static void report_vsync_diagnostics(int frame) {
    DWM_TIMING_INFO timing = {};
    if (!dwm_timing(&timing) || timing.qpcRefreshPeriod <= 0) return;

    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);

    int64_t swap_qpc = present_last_swap_qpc() > 0 ? present_last_swap_qpc() : now.QuadPart;
    int64_t phase_qpc = (swap_qpc - (int64_t)timing.qpcVBlank) % (int64_t)timing.qpcRefreshPeriod;
    if (phase_qpc < 0) phase_qpc += timing.qpcRefreshPeriod;
    float phase_pct = (float)phase_qpc * 100.0f / (float)timing.qpcRefreshPeriod;
    float phase_ms = (float)phase_qpc * 1000.0f / (float)freq.QuadPart;
    float refresh_ms = (float)timing.qpcRefreshPeriod * 1000.0f / (float)freq.QuadPart;
    int scanline = (int)(phase_pct * (float)g_video.window_h / 100.0f);

    static uint64_t s_last_dropped = 0, s_last_missed = 0;
    uint64_t new_dropped = timing.cFramesDropped - s_last_dropped;
    uint64_t new_missed = timing.cFramesMissed - s_last_missed;
    s_last_dropped = timing.cFramesDropped;
    s_last_missed = timing.cFramesMissed;

    bool tearing_risk = !(g_video.pacing == PACING_DRIVER || g_video.pacing == PACING_DWM);
    bool in_tear_zone = tearing_risk && phase_pct >= 10.0f && phase_pct <= 90.0f;
    const char *status = "TEAR_FREE (Display Scanout Synced)";
    if (!g_config.vsync) status = "VSYNC_OFF (Unsynchronized Presentation)";
    else if (tearing_risk) status = "TEARING_VULNERABLE (Direct Flip / Unsynchronized Scanout)";
    if (in_tear_zone) status = "ACTIVE_TEAR_ZONE (Swap mid-scanout!)";

    printf("[VSYNC DIAG f=%d] gpu=\"%s\" | SwapCtrl=%d | DWM: comp=%s dropped=%llu(+%llu) missed=%llu(+%llu) late=%llu | "
           "vblank_phase=%.2fms/%.2fms (%.1f%%, ~line %d/%d) | status=[%s]\n",
           frame, g_video.gl_renderer ? g_video.gl_renderer : "Unknown", g_video.swap_control,
           dwm_composition_enforced() ? "ENFORCED" : "DEFAULT",
           (unsigned long long)timing.cFramesDropped, (unsigned long long)new_dropped,
           (unsigned long long)timing.cFramesMissed, (unsigned long long)new_missed,
           (unsigned long long)timing.cFramesLate,
           phase_ms, refresh_ms, phase_pct, scanline, g_video.window_h, status);

    if (in_tear_zone) {
        printf("[!] SCREEN TEAR WARNING: Swap occurred at scanline ~%d/%d without VBlank lock! Tearing is active.\n",
               scanline, g_video.window_h);
    }
}

void engine_report_telemetry(const EngineSnapshot &s, int frame, uint32_t run_result, uint32_t passed_first_frame) {
    if (!g_debug_mode) return;
    static int64_t s_last_report_us = 0;
    static uint32_t s_last_ce_state = 0xFFFFFFFF;
    int64_t now = perf_now_us();
    if (!(frame <= 10 || (now - s_last_report_us) >= 1000000LL || s.ce_state != s_last_ce_state)) return;
    s_last_report_us = now;
    s_last_ce_state = s.ce_state;

    uint32_t draw_arrays = 0, draw_elements = 0, clears = 0, fbo = 0;
    bridge_gles_get_frame_stats(&draw_arrays, &draw_elements, &clears, &fbo);
    printf("[FRAME %d] ret=%u passed=%u swap=%u drv=%u ctx=0x%08X | ce=(st=%u p68=%u p69=%u) game=(ptr=0x%08X run=%u opt25=%u pl=%u) "
           "p0=(ptr=0x%08X flg=0x%X cam=0x%08X hud=0x%08X scn=0x%08X 8d=%u 8e=%u vw=%.1f vh=%.1f) rend=(hud_cnt=%u) | heap=%uMB | "
           "draw_el=%u draw_ar=%u clr=%u fbo=%u\n",
           frame, run_result, passed_first_frame, s.want_swap, s.gfx_driver, s.gfx_context,
           s.ce_state, s.ce_p68, s.ce_p69,
           s.game, s.game_run, s.opt_render, s.game_players,
           s.p0, s.p0_flags, s.p0_camera, s.p0_hud, s.p0_scene, s.p0_8d, s.p0_8e, s.p0_view_w, s.p0_view_h,
           s.hud_count, bridge_libc_get_heap_used_mb(), draw_elements, draw_arrays, clears, fbo);
    bridge_gles_reset_frame_stats();

    // Net malloc/free/mmap accounting: if malloc and free bytes track closely, heap exhaustion is fragmentation;
    // if free lags far behind malloc it is a leak, and bridge_libc_dump_leak_report() shows which call site owns it.
    bridge_libc_dump_mem_report();
    report_vsync_diagnostics(frame);
}

bool engine_apply_frame_fixups(Engine &engine, const EngineSnapshot &s, int frame) {
    elf32_image_t *img = engine.img;

    // Ensure graphics driver mode is GLES2 (3)
    if (s.gfx_driver != 3) {
        if (g_debug_mode) printf("[!] eDeviceDriver is %u (expected 3 for GLES2)! Setting to 3...\n", s.gfx_driver);
        guest_write32(img, engine.base + ENGINE_RVA_GFX_DRIVER, 3);
    }

    // Ensure Player 0 rendering is enabled
    if (s.p0 && (s.p0_flags & 8) == 0) {
        if (g_debug_mode) printf("[!] Player 0 rendering disabled (flags=0x%X)! Enabling bit 3...\n", s.p0_flags);
        guest_write32(img, s.p0 + 8, guest_read<uint32_t>(img, s.p0 + 8) | 8);
    }

    // If Option 0x19 (render enable) is 0, enable it
    if (s.game && s.opt_render == 0) {
        if (g_debug_mode) printf("[!] Option 0x19 (RenderEnable) is 0! Enabling via Game::SetOption(0x19, 1, 1)...\n");
        if (engine.sym.game_set_option) dynarmic_call(engine.host, engine.sym.game_set_option, s.game, 0x19, 1, 1);
        else guest_write32(img, s.game + (0x19 + 0x6a) * 4, 1);
    }

    // At frame 25, kickstart MainAI events if no draw calls have happened
    if (frame == 25 && engine.sym.send_event_to_current_user) {
        if (g_debug_mode) printf("[+] Frame 25: Dispatching MainAI startup events...\n");
        engine_send_ai_event(engine, "MainAI", "onEnableRendering");
        engine_send_ai_event(engine, "MainAI", "onHideBlackScreen");
        engine_send_ai_event(engine, "MainAI", "onMainMenu");
    }

    static bool s_game_did_run = false;
    if (s.game_run == 1) s_game_did_run = true;

    // If game is in state 5 and game has not started yet, kickstart it
    if (!s_game_did_run && s.ce_state == 5 && s.game && s.game_run == 0 && frame <= 30) {
        if (g_debug_mode) printf("[!] State 5 active but game_run==0! Kickstarting Game::Run()...\n");
        if (engine.sym.game_run) {
            dynarmic_call(engine.host, engine.sym.game_run, s.game, 0, 0, 0);
        } else if ((uint64_t)s.game + 0x12 <= img->mem_size) {
            img->mem[s.game + 0x10] = 1;
            img->mem[s.game + 0x11] = 0;
        }
        if ((uint64_t)s.client_engine + 0x6a <= img->mem_size) img->mem[s.client_engine + 0x69] = 0;
    }

    // If game was running and has now stopped or requested stop, exit cleanly
    if (s_game_did_run && (s.game_run == 0 || s.ce_p68 != 0 || s.ce_p69 != 0)) {
        if (g_debug_mode) {
            printf("[+] In-game quit detected (game_run=%u, ce_p68=%u, ce_p69=%u). Terminating cleanly...\n",
                   s.game_run, s.ce_p68, s.ce_p69);
        }
        return true;
    }
    return false;
}
