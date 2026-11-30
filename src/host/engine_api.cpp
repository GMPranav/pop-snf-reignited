#include "engine_api.h"
#include "log.h"
#include "bridge/bridge_jni.h"
#include "runtime/guest_memory_map.h"

#include <stdio.h>
#include <string.h>

/* Passes a float in a core register */
static inline uint32_t float_bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

static uint32_t write_guest_str(elf32_image_t *img, uint32_t addr, uint32_t capacity, const char *s) {
    snprintf((char*)(img->mem + addr), capacity, "%s", s);
    return addr;
}

static void log_step(const char *what) {
    if (g_debug_mode) printf("[+] %s...\n", what);
}

void engine_resolve_symbols(Engine &engine) {
#define ENGINE_SYMBOL_RESOLVE(member, name) engine.sym.member = elf32_lookup_symbol(engine.img, name);
    ENGINE_SYMBOL_LIST(ENGINE_SYMBOL_RESOLVE)
#undef ENGINE_SYMBOL_RESOLVE
}

void engine_boot(Engine &engine, const char *language, int render_w, int render_h) {
    elf32_image_t *img = engine.img;
    dynarmic_host_t *host = engine.host;
    const EngineSymbols &sym = engine.sym;

    // System version and path metadata buffers
    write_guest_str(img, STR_VER_ADDR, STR_SLOT_SIZE, "v.1.0-pc");
    write_guest_str(img, STR_DIR_ADDR, STR_SLOT_SIZE, ".");
    write_guest_str(img, STR_LANG_ADDR, STR_SLOT_SIZE, language);
    write_guest_str(img, CSTR_LANG_ADDR, STR_SLOT_SIZE, language);

    // Execute .init_array constructors
    elf32_module_t *mod = elf32_get_module(img, 0);
    if (mod && mod->init_array && mod->init_array_count > 0) {
        if (g_debug_mode) printf("[+] Executing %u .init_array constructors...\n", mod->init_array_count);
        for (uint32_t i = 0; i < mod->init_array_count; ++i) {
            uint32_t fn = mod->init_array[i];
            if (fn != 0 && fn != 0xFFFFFFFFu) dynarmic_call(host, fn, 0, 0, 0, 0);
        }
        if (g_debug_mode) printf("[+] Static constructors initialized!\n");
    }

    if (sym.jni_on_load) {
        log_step("Calling JNI_OnLoad");
        dynarmic_call(host, sym.jni_on_load, FAKE_VM_ADDR, 0, 0, 0);
    }
    if (sym.set_build_type) {
        log_step("Setting build type to 1 (Google Play)");
        dynarmic_call(host, sym.set_build_type, FAKE_ENV_ADDR, 0, 1, 0);
    }
    if (sym.set_version_code) {
        log_step("Setting version code");
        dynarmic_call(host, sym.set_version_code, FAKE_ENV_ADDR, 0, STR_VER_ADDR, 0);
    }
    if (sym.set_system_version) {
        log_step("Setting system version");
        dynarmic_call(host, sym.set_system_version, FAKE_ENV_ADDR, 0, STR_VER_ADDR, 0);
    }
    if (sym.set_directories) {   /* 3 path args: cache, home, pack */
        log_step("Setting engine directories");
        uint32_t stack_args[] = { STR_DIR_ADDR };
        dynarmic_call_stack(host, sym.set_directories, FAKE_ENV_ADDR, 0, STR_DIR_ADDR, STR_DIR_ADDR, stack_args, 1);
    }
    if (sym.surface_created) {
        log_step("Creating engine surface");
        dynarmic_call(host, sym.surface_created, 0, 0, 0, 0);
    }
    if (sym.surface_changed) {
        if (g_debug_mode) printf("[+] Setting surface dimensions (%dx%d)...\n", render_w, render_h);
        dynarmic_call(host, sym.surface_changed, FAKE_ENV_ADDR, 0, render_w, render_h);
    }
    if (sym.initialize) {
        log_step("Calling engineInitialize");
        dynarmic_call(host, sym.initialize, FAKE_ENV_ADDR, 0, 0, 0);
    }
    if (sym.window_focus_change) {
        log_step("Informing engine of Window Focus (true)");
        dynarmic_call(host, sym.window_focus_change, FAKE_ENV_ADDR, 0, 1, 0);
    }
    if (sym.pause) {
        dynarmic_call(host, sym.pause, FAKE_ENV_ADDR, 0, 0, 0);
    }
    // Expand S3DX::AIVariable StringPool from default 1MB to 16MB
    if (sym.reset_string_pool) {
        log_step("Expanding S3DX::AIVariable::StringPool to 16 MB");
        dynarmic_call(host, sym.reset_string_pool, 16 * 1024 * 1024, 0, 0, 0);
    }
}

uint32_t engine_run_frame(Engine &engine) {
    dynarmic_host_t *host = engine.host;
    const EngineSymbols &sym = engine.sym;

    // Overlay movies are not played: acknowledge a requested one so the game proceeds
    if (sym.overlay_movie_changed && dynarmic_call(host, sym.overlay_movie_changed, FAKE_ENV_ADDR, 0, 0, 0)) {
        const char *path = "";
        if (sym.overlay_movie) {
            uint32_t str = dynarmic_call(host, sym.overlay_movie, FAKE_ENV_ADDR, 0, 0, 0);
            path = str ? (const char*)(engine.img->mem + str) : "";
            if (path[0]) printf("[+] Overlay movie requested: '%s'\n", path);
        }
        if (path[0] && sym.overlay_movie_stopped) {
            printf("[+] Signalling overlay movie stopped to proceed...\n");
            dynarmic_call(host, sym.overlay_movie_stopped, FAKE_ENV_ADDR, 0, 0, 0);
        }
    }

    return dynarmic_call(host, sym.run_one_frame, FAKE_ENV_ADDR, 0, 0, 0);
}

/* Clears the AIStack temporary handles array; without this it grows by megabytes */
static void reset_ai_temporary_handles(Engine &engine) {
    const EngineSymbols &sym = engine.sym;
    elf32_image_t *img = engine.img;
    if (!sym.kernel_get_instance || !sym.ai_stack_clear_temp) return;

    static uint32_t s_ai_stack = 0;
    if (!s_ai_stack) {
        uint32_t kernel = dynarmic_call(engine.host, sym.kernel_get_instance, 0, 0, 0, 0);
        if (kernel && kernel + 0x84 + 4 <= img->mem_size) {
            uint32_t ai_engine = *(uint32_t*)(img->mem + kernel + 0x84);
            if (ai_engine && ai_engine + 0x18 + 4 <= img->mem_size) {
                s_ai_stack = *(uint32_t*)(img->mem + ai_engine + 0x18);
                if (s_ai_stack && g_debug_mode) {
                    printf("[+] AIStack temporary handles auto-cleanup active (AIStack=0x%08X)\n", s_ai_stack);
                }
            }
        }
    }
    if (s_ai_stack && s_ai_stack + 0x18 + 4 <= img->mem_size && *(uint32_t*)(img->mem + s_ai_stack + 0x18) > 0) {
        dynarmic_call(engine.host, sym.ai_stack_clear_temp, s_ai_stack, 0, 0, 0);
    }
}

void engine_end_frame(Engine &engine) {
    // Reset S3DX::AIVariable StringPool cursor for next frame
    if (engine.sym.reset_string_pool) {
        dynarmic_call(engine.host, engine.sym.reset_string_pool, 0, 0, 0, 0);
    }
    reset_ai_temporary_handles(engine);
}

void engine_send_key(Engine &engine, int android_keycode, bool down) {
    uint32_t entry = down ? engine.sym.key_down : engine.sym.key_up;
    // unicode=0 so the engine evaluates the keycode via its jump table: a non-zero unicode value bypasses the
    // keycode table and routes to Space (0x24).
    if (entry) dynarmic_call(engine.host, entry, FAKE_ENV_ADDR, 0, android_keycode, 0);
}

void engine_mouse_button(Engine &engine, float x, float y, bool down) {
    uint32_t entry = down ? engine.sym.mouse_down : engine.sym.mouse_up;
    if (entry) dynarmic_call(engine.host, entry, FAKE_ENV_ADDR, 0, float_bits(x), float_bits(y));
}

void engine_mouse_move(Engine &engine, float x, float y) {
    if (engine.sym.mouse_move) {
        dynarmic_call(engine.host, engine.sym.mouse_move, FAKE_ENV_ADDR, 0, float_bits(x), float_bits(y));
    }
}

void engine_mouse_hover(Engine &engine, float x, float y, int render_w, int render_h) {
    // S3DClient_iPhone_OnMouseMoved updates the mouse coordinates in normalized screen space [-1, 1] without
    // pressing a button: PC hover states work and one click is enough.
    if (!engine.sym.mouse_hover) return;
    float nx = (2.0f * x / (float)render_w) - 1.0f;
    float ny = (2.0f * ((float)render_h - y) / (float)render_h) - 1.0f;
    dynarmic_call(engine.host, engine.sym.mouse_hover, float_bits(nx), float_bits(ny), 0, 0);
}

void engine_touch(Engine &engine, float x, float y, int phase, int render_w, int render_h) {
    if (!engine.sym.touches_change) return;

    // The ShiVa3D touch buffer is a flat float array: [x, y, phase] per touch point
    float *buf = (float*)(engine.img->mem + GUEST_TOUCH_BUFFER_ADDR);
    buf[0] = x;
    buf[1] = y;
    buf[2] = (float)phase;

    // engineOnTouchesChange(env, obj, buffer, numTouches=1, screenW, screenH): the last two go on the stack
    uint32_t stack_args[2] = { (uint32_t)render_w, (uint32_t)render_h };
    dynarmic_call_stack(engine.host, engine.sym.touches_change, FAKE_ENV_ADDR, 0, GUEST_TOUCH_BUFFER_ADDR, 1,
                        stack_args, 2);
}

void engine_send_ai_event(Engine &engine, const char *ai_name, const char *event_name) {
    if (!engine.sym.send_event_to_current_user) return;
    uint32_t ai = write_guest_str(engine.img, GUEST_AI_NAME_ADDR, GUEST_AI_STR_SIZE, ai_name);
    uint32_t event = write_guest_str(engine.img, GUEST_AI_EVENT_ADDR, GUEST_AI_STR_SIZE, event_name);
    if (g_debug_mode) printf("[+] Dispatching AI event '%s' -> '%s'...\n", ai_name, event_name);
    dynarmic_call(engine.host, engine.sym.send_event_to_current_user, ai, event, 0, 0);
}
