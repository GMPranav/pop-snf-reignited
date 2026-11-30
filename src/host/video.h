#pragma once
/* The game window: GL context, render resolution to window scaling, and how presentation is paced. */

#include <SDL2/SDL.h>

/* How frames are paced, resolved once by video_create() */
enum PacingMode { PACING_OFF = 0, PACING_DRIVER, PACING_DWM, PACING_SOFTWARE };

struct VideoState {
    int render_w = 1280, render_h = 720;      /* resolution the engine renders at */
    int window_w = 1280, window_h = 720;      /* drawable size of the window */
    int display_hz = 60;
    const char *gl_vendor = "Unknown";
    const char *gl_renderer = "Unknown";

    /* Where the rendered image lands in the window (letterbox / pillarbox) */
    int dst_x = 0, dst_y = 0, dst_w = 1280, dst_h = 720;
    float scale_x = 1.0f, scale_y = 1.0f;
    bool scaling_active = false;

    bool offscreen = false;                   /* guest renders into an offscreen FBO blitted to the window */
    bool hybrid_discrete_gpu = false;         /* rendering on the discrete GPU of a hybrid laptop */
    int multisample_buffers = 0;              /* of the window framebuffer */
    int swap_control = 0;
    PacingMode pacing = PACING_OFF;
};

extern VideoState g_video;

/* Creates the window and GL context from the configuration and resolves frame pacing. */
bool video_create(const char *title, SDL_Window **window, SDL_GLContext *context);

/* Initializes the GLES bridge and, where the window framebuffer is not good enough, the offscreen framebuffer. */
void video_init_rendering(void);

/* Call when the window size changes. */
void video_resize(SDL_Window *window);

/* Window pixel coordinates to render resolution coordinates */
void video_window_to_render(float &x, float &y);

const char *pacing_mode_name(PacingMode mode);
