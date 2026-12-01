/*
 * PoPSnF_Reignited.exe: runs the Android engine library (libS3DClient.so, ARMv7) on Windows x64 through the
 * Dynarmic JIT. This file is the start-up sequence and the frame loop; the parts live in host/, bridge/,
 * runtime/, engine/ and mods/ (see SOURCE_ARCHITECTURE.md).
 */
#include <stdio.h>
#include <string.h>
#include <string>

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <windows.h>
#include <mmsystem.h> /* timeBeginPeriod / timeEndPeriod */

#include "build_version.h"
#include "config.h"
#include "bridge/bridge_gles.h"
#include "bridge/bridge_jni.h"
#include "bridge/bridge_libc.h"
#include "bridge/bridge_openal.h"
#include "common/sha256.h"
#include "debug/test_harness.h"
#include "engine/engine_version.h"
#include "host/engine_api.h"
#include "host/engine_patches.h"
#include "host/engine_state.h"
#include "host/frame_pacing.h"
#include "host/input_mapper.h"
#include "host/log.h"
#include "host/log_tee.h"
#include "host/perf_profiler.h"
#include "host/startup_splash.h"
#include "host/video.h"
#include "host/watchdog.h"
#include "host/win32_platform.h"
#include "mods/soft_mods.h"
#include "runtime/guest_memory_map.h"

#if defined(SNF_DEBUG) && SNF_DEBUG
bool g_debug_mode = true;
#else
bool g_debug_mode = false;
#endif

extern "C" {
    /* Allow Windows UserGpuPreferences and user settings to control GPU routing */
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000000;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 0;
    /* Host address of guest address 0; PoPSnF_LiveSplit.asl finds it through this export */
    __declspec(dllexport) uint8_t *g_guest_memory_base = nullptr;
}

struct Options {
    const char *language = nullptr;
    bool allow_unknown_engine = false;
};

static Options parse_command_line(int argc, char **argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--debug") == 0) {
            g_debug_mode = true;
        } else if (strcmp(argv[i], "--no-debug") == 0) {
            g_debug_mode = false;
        } else if ((strcmp(argv[i], "--lang") == 0 || strcmp(argv[i], "--language") == 0) && i + 1 < argc) {
            options.language = argv[++i];
        } else if (strcmp(argv[i], "--allow-unknown-engine") == 0) {
            options.allow_unknown_engine = true;
        } else {
            test_harness_parse_arg(i, argc, argv);
        }
    }
    return options;
}

static int fail_startup(const char *title, const std::string &message) {
    fprintf(stderr, "[-] %s: %s\n", title, message.c_str());
    MessageBoxA(NULL, message.c_str(), title, MB_ICONERROR | MB_OK);
    return 1;
}

static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != nullptr;
}

/* Loads, verifies and patches the engine library. Returns 0, or the process exit code. */
static int load_engine(Engine &engine, const Options &options) {
    if (!file_exists("S3DMain.stk")) {
        return fail_startup("Assets Missing", "S3DMain.stk is missing from the game directory!\n\n"
            "Please run PoPSnF_Launcher.exe and click 'Extract Game Assets' to unpack your APK first.");
    }
    const char *so_path = "libS3DClient.so";
    if (!file_exists(so_path)) {
        return fail_startup("Library Missing", "libS3DClient.so is missing from the game directory!\n\n"
            "Please run PoPSnF_Launcher.exe and click 'Extract Game Assets' to unpack your APK first.");
    }

    // Every patch and structure offset belongs to one exact build of the library
    char hash[SHA256_HEX_LEN] = "";
    if (!sha256_file_hex(so_path, hash) || strcmp(hash, ENGINE_SO_SHA256) != 0) {
        if (!options.allow_unknown_engine) {
            return fail_startup("Unsupported Game Version", std::string(
                "libS3DClient.so is not the version this port supports, so it cannot be patched safely.\n\n"
                "Expected SHA-256:\n") + ENGINE_SO_SHA256 + "\n\nFound:\n" + (hash[0] ? hash : "(unreadable)") +
                "\n\nExtract the assets again from the supported Android APK (see SETUP.md).");
        }
        fprintf(stderr, "[!] Unknown libS3DClient.so (SHA-256 %s); continuing because of --allow-unknown-engine\n", hash);
    }

    if (g_debug_mode) printf("[+] Loading %s into guest address space...\n", so_path);
    elf32_module_t *module = elf32_load_module(engine.img, so_path, GUEST_MODULE_BASE);
    if (!module) return fail_startup("Library Load Failed", std::string("Failed to load ") + so_path);
    engine.base = module->base;
    if ((uint64_t)module->base + module->size > GUEST_JNI_STRINGS_ADDR) {
        return fail_startup("Library Load Failed", "libS3DClient.so does not fit in its guest memory region");
    }

    char error[256] = "";
    std::string reason;
    if (!soft_mods_apply_patches(engine.img, engine.base, error, sizeof(error))) reason = error;
    else engine_apply_patches(engine.img, engine.base, g_video.render_w, g_video.render_h, &reason);
    if (!reason.empty()) {
        return fail_startup("Unsupported Game Version", "The engine library could not be patched:\n" + reason);
    }

    engine_resolve_symbols(engine);
    return 0;
}

/* One frame of the engine, from the guest call to its per-frame clean-up. Returns false to leave the game. */
static bool run_engine_frame(Engine &engine, SDL_Window *window, Watchdog &watchdog,
                             int64_t &swap_us, int64_t frame_start_us, int64_t &engine_us) {
    static int s_frame = 0;
    static bool s_first_passed = false;
    ++s_frame;
    watchdog.frame_started((uint32_t)s_frame);
    if (test_harness_frame_limit_reached(s_frame)) return false;

    const uint32_t result = engine_run_frame(engine);
    test_harness_after_frame(engine, s_frame);

    const int64_t swap_start = perf_now_us();
    if (g_video.scaling_active && !g_video.offscreen) {
        bridge_gles_render_letterbox_bars(g_video.window_w, g_video.window_h);
    }
    uint32_t passed = 0;
    bool present = true;
    if (engine.sym.did_pass_first_frame) {
        passed = dynarmic_call(engine.host, engine.sym.did_pass_first_frame, FAKE_ENV_ADDR, 0, 0, 0);
        if (!passed) {
            present = false;
        } else if (!s_first_passed) {
            s_first_passed = true;
            if (g_debug_mode) printf("[!!!] ENGINE PASSED FIRST FRAME at frame %d!\n", s_frame);
        }
    }
    if (present) present_frame(window);
    if (g_video.offscreen) bridge_gles_begin_frame();
    const int64_t swap_end = perf_now_us();

    const EngineSnapshot state = engine_read_snapshot(engine);
    // Diagnostics (leaks, missing assets, performance spikes) are stamped with "where in the game" they happened
    bridge_libc_set_scene_context(state.p0_scene, state.game, state.ce_state, (uint32_t)s_frame);
    perf_set_scene(state.p0_scene, state.ce_state);
    soft_mods_apply_hud(engine.img, state.p0 ? state.p0_hud : 0, state.p0 ? state.p0_scene : 0,
                        (float)g_video.render_w / (float)g_video.render_h);
    engine_report_telemetry(state, s_frame, result, passed);
    if (engine_apply_frame_fixups(engine, state, s_frame)) return false;

    if (!result && g_debug_mode) {
        static int s_yields = 0;
        if (++s_yields <= 5 || s_yields % 60 == 0) {
            printf("[*] engineRunOneFrame yielded (returned 0, count=%d)\n", s_yields);
        }
    }
    engine_end_frame(engine);

    // Everything up to here except presentation counts as engine time
    swap_us = swap_end - swap_start;
    engine_us = (perf_now_us() - frame_start_us) - swap_us;
    return true;
}

static void game_loop(Engine &engine, SDL_Window *window, Watchdog &watchdog) {
    bool running = true;
    while (running) {
        if (bridge_is_exit_requested()) {
            if (g_debug_mode) {
                printf("[+] Bridge exit requested (code=%d). Terminating main loop...\n", bridge_get_exit_code());
            }
            break;
        }

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_RESIZED || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    video_resize(window);
                }
            } else {
                input_handle_event(engine, event);
            }
        }
        input_update(engine);

        const int64_t frame_start_us = perf_now_us();
        int64_t engine_us = 0, swap_us = 0;
        if (perf_enabled()) perf_frame_begin();

        if (engine.sym.run_one_frame &&
            !run_engine_frame(engine, window, watchdog, swap_us, frame_start_us, engine_us)) {
            running = false;
        }

        const int64_t sleep_us = limit_frame_rate(frame_start_us);
        if (running && perf_enabled() && engine.sym.run_one_frame) {
            static int s_perf_frame = 0;
            perf_frame_end(++s_perf_frame, engine_us > 0 ? engine_us : 0, swap_us > 0 ? swap_us : 0, sleep_us);
        }
    }
}

int main(int argc, char *argv[]) {
    // Everything, logs included, lives beside the executable, wherever it was started from
    platform_use_exe_dir_as_cwd();
    // The debug switch decides where output goes, so it is read before anything prints
    const Options options = parse_command_line(argc, argv);

    bridge_libc_set_debug_mode(g_debug_mode ? 1 : 0);
    bridge_jni_set_debug_mode(g_debug_mode ? 1 : 0);
    bridge_gles_set_debug_mode(g_debug_mode ? 1 : 0);

    if (g_debug_mode) {
        platform_attach_console();
        log_tee_start();
    }
    /* 1ms Windows timer resolution, so SDL_Delay/Sleep() wake within ~1ms instead of the default 15.6ms (the main
     * cause of frame-time jitter when software-capping the frame rate). Balanced by timeEndPeriod at shutdown. */
    timeBeginPeriod(1);
    perf_init(); /* in every build: the frame limiter depends on it */
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("=============================================================================\n");
    printf(" Prince of Persia: Shadow and the Flame - Reignited [%s]\n", BUILD_TAG);
    printf(" Mode: %s\n", g_debug_mode ? "DEBUG (telemetry, logging, and profiling enabled)" : "PRODUCTION (optimized)");
    printf("=============================================================================\n");
    test_harness_announce();

    /* This process handles DPI itself (per-monitor v2): the sizes passed to SDL_CreateWindow are physical pixels,
     * matching the configuration exactly even with display scaling. */
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "[-] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    input_open_controller();

    g_config.load("config.ini");
    if (options.language && options.language[0]) {
        snprintf(g_config.language, sizeof(g_config.language), "%s", options.language);
    }
    bridge_jni_set_language(g_config.language);
    soft_mods_config_t mods = {};
    mods.clean_main_menu = g_config.mod_clean_main_menu;
    mods.clean_shop = g_config.mod_clean_shop;
    mods.clean_level_complete = g_config.mod_clean_level_complete;
    mods.clean_touch_hud = g_config.mod_clean_touch_hud;
    soft_mods_init(&mods);
    platform_apply_display_settings(g_config.gpu_preference);
    g_max_anisotropy = (float)g_config.anisotropic;
    bridge_jni_set_screen_size(g_config.width, g_config.height);

    SDL_Window *window = nullptr;
    SDL_GLContext gl_context = nullptr;
    const char *title = g_debug_mode ? "Prince of Persia: Shadow and the Flame - Reignited [" BUILD_TAG "]"
                                     : "Prince of Persia: Shadow and the Flame - Reignited";
    if (!video_create(title, &window, &gl_context)) return 1;
    show_startup_splash(window);
    video_init_rendering();
    perf_open_log();
    bridge_openal_init();
    bridge_libc_set_root_dir(".");

    // Clean up any stray temporary files left on disk by earlier builds
    remove(".nomedia");
    remove("~tempgd!ms!k!gr!c!m!gff!crs.xkv");
    remove("~tempgd!ms!k!gr!c!m!n!g!q.xkv");

    // 512 MB of guest address space: the heap (gameplay stabilizes at ~45-70 MB) and a 32 MB ARM stack
    Engine engine;
    if (g_debug_mode) printf("[+] Creating guest address space (%u MB)...\n", GUEST_MEMORY_SIZE >> 20);
    engine.img = elf32_image_create(GUEST_MEMORY_SIZE);
    if (!engine.img) return fail_startup("Out Of Memory", "Failed to allocate the guest address space.");
    g_guest_memory_base = engine.img->mem;
    bridge_libc_init_heap(engine.img);
    bridge_jni_setup(engine.img); // Android JNI and JavaVM tables

    if (int code = load_engine(engine, options)) return code;

    if (g_debug_mode) printf("[+] Initializing Dynarmic ARMv7 JIT...\n");
    engine.host = dynarmic_host_create(engine.img);
    if (!engine.host) {
        fprintf(stderr, "[-] Failed to initialize Dynarmic host!\n");
        return 1;
    }
    Watchdog watchdog;
    if (g_debug_mode) watchdog.start(engine.host);

    engine_boot(engine, g_config.language, g_video.render_w, g_video.render_h);
    if (g_debug_mode) printf("[+] Entering game loop!\n");
    game_loop(engine, window, watchdog);

    if (g_debug_mode) printf("[+] Shutting down engine...\n");
    watchdog.stop();
    perf_close(); /* before the guest goes away: the profiler's summary reads its symbols */
    if (g_debug_mode) {
        bridge_libc_dump_missing_assets();
        bridge_libc_dump_mem_report();
        bridge_libc_dump_leak_report(20);
        bridge_libc_dump_churn_report(20);
    }
    dynarmic_host_destroy(engine.host);
    elf32_image_destroy(engine.img);
    bridge_openal_shutdown();
    bridge_libc_cleanup_mem_vfs();

    input_close_controller();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    timeEndPeriod(1);
    log_tee_close();

    if (g_debug_mode) printf("[+] Goodbye!\n");
    return 0;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return main(__argc, __argv);
}
