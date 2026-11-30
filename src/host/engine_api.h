#pragma once
/* The guest engine as seen by the host: its exported entry points and the calls made into them. */

#include <stdint.h>
#include "elf32/elf32_loader.h"
#include "runtime/dynarmic_host.h"

/* X(member, exported symbol) */
#define ENGINE_SYMBOL_LIST(X) \
    X(jni_on_load,               "JNI_OnLoad") \
    X(initialize,                "Java_com_ubisoft_pop2_S3DRenderer_engineInitialize") \
    X(run_one_frame,             "Java_com_ubisoft_pop2_S3DRenderer_engineRunOneFrame") \
    X(did_pass_first_frame,      "Java_com_ubisoft_pop2_S3DRenderer_engineDidPassFirstFrame") \
    X(set_system_version,        "Java_com_ubisoft_pop2_S3DRenderer_engineSetSystemVersion") \
    X(set_directories,           "Java_com_ubisoft_pop2_S3DRenderer_engineSetDirectories") \
    X(pause,                     "Java_com_ubisoft_pop2_S3DRenderer_enginePause") \
    X(surface_created,           "Java_com_ubisoft_pop2_S3DRenderer_engineOnSurfaceCreated") \
    X(surface_changed,           "Java_com_ubisoft_pop2_S3DRenderer_engineOnSurfaceChanged") \
    X(mouse_move,                "Java_com_ubisoft_pop2_S3DRenderer_engineOnMouseMove") \
    X(mouse_hover,               "S3DClient_iPhone_OnMouseMoved") \
    X(mouse_down,                "Java_com_ubisoft_pop2_S3DRenderer_engineOnMouseButtonDown") \
    X(mouse_up,                  "Java_com_ubisoft_pop2_S3DRenderer_engineOnMouseButtonUp") \
    X(key_down,                  "Java_com_ubisoft_pop2_S3DRenderer_engineOnKeyboardKeyDown") \
    X(key_up,                    "Java_com_ubisoft_pop2_S3DRenderer_engineOnKeyboardKeyUp") \
    X(touches_change,            "Java_com_ubisoft_pop2_S3DRenderer_engineOnTouchesChange") \
    X(set_build_type,            "Java_com_ubisoft_pop2_POP2_SetBuildType") \
    X(set_version_code,          "Java_com_ubisoft_pop2_POP2_SetVersionCode") \
    X(window_focus_change,       "Java_com_ubisoft_pop2_POP2_windowFocusChange") \
    X(overlay_movie_changed,     "Java_com_ubisoft_pop2_S3DRenderer_engineGetOverlayMovieHasChanged") \
    X(overlay_movie_stopped,     "Java_com_ubisoft_pop2_S3DRenderer_engineOnOverlayMovieStopped") \
    X(overlay_movie,             "Java_com_ubisoft_pop2_S3DRenderer_engineGetOverlayMovie") \
    X(want_swap_buffers,         "Java_com_ubisoft_pop2_S3DRenderer_engineGetWantSwapBuffers") \
    X(send_event_to_current_user, "S3DClient_SendEventToCurrentUser") \
    X(reset_string_pool,         "_ZN4S3DX10AIVariable15ResetStringPoolEj") \
    X(kernel_get_instance,       "_ZN7Pandora10EngineCore6Kernel11GetInstanceEv") \
    X(ai_stack_clear_temp,       "_ZN7Pandora10EngineCore7AIStack21ClearTemporaryHandlesEv") \
    X(game_set_option,           "_ZN7Pandora10EngineCore4Game9SetOptionEjjb") \
    X(game_run,                  "_ZN7Pandora10EngineCore4Game3RunEv")

/* Guest addresses of the entry points; 0 if the binary does not export one */
struct EngineSymbols {
#define ENGINE_SYMBOL_MEMBER(member, name) uint32_t member = 0;
    ENGINE_SYMBOL_LIST(ENGINE_SYMBOL_MEMBER)
#undef ENGINE_SYMBOL_MEMBER
};

struct Engine {
    elf32_image_t *img = nullptr;
    dynarmic_host_t *host = nullptr;
    uint32_t base = 0;              /* load address of libS3DClient.so */
    EngineSymbols sym;
};

void engine_resolve_symbols(Engine &engine);

/* Writes the start-up strings, runs the static constructors and the Android start-up sequence. */
void engine_boot(Engine &engine, const char *language, int render_w, int render_h);

/* One engine frame (also acknowledges requested overlay movies). Returns engineRunOneFrame's result. */
uint32_t engine_run_frame(Engine &engine);

/* Releases the per-frame script memory the engine expects its Android host to reset. */
void engine_end_frame(Engine &engine);

/* Android keycodes (see input_bindings.h) */
void engine_send_key(Engine &engine, int android_keycode, bool down);

/* Pointer input, in render resolution coordinates */
void engine_mouse_button(Engine &engine, float x, float y, bool down);     /* click */
void engine_touch(Engine &engine, float x, float y, int phase, int render_w, int render_h);
void engine_mouse_hover(Engine &engine, float x, float y, int render_w, int render_h);  /* move without pressing */
void engine_mouse_move(Engine &engine, float x, float y);

void engine_send_ai_event(Engine &engine, const char *ai_name, const char *event_name);

/* Touch phases (Android MotionEvent ACTION values) */
enum { TOUCH_PHASE_DOWN = 0, TOUCH_PHASE_MOVE = 1, TOUCH_PHASE_UP = 2 };
