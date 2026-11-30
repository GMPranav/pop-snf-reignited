#include "video.h"
#include "log.h"
#include "win32_platform.h"
#include "config.h"
#include "gpu_detect.h"
#include "bridge/bridge_gles.h"

#include <GL/gl.h>
#include <stdio.h>

VideoState g_video;

const char *pacing_mode_name(PacingMode mode) {
    static const char *names[] = { "off (FPS limiter)", "driver swap interval", "DWM compositor flush",
                                   "software limiter at refresh rate" };
    return names[mode];
}

/* Maps the render resolution onto a window of win_w x win_h, keeping the aspect ratio */
static void update_viewport_scaling(int win_w, int win_h) {
    if (win_w <= 0 || win_h <= 0) return;
    VideoState &v = g_video;
    v.window_w = win_w;
    v.window_h = win_h;

    if (win_w == v.render_w && win_h == v.render_h) {
        v.scaling_active = false;
        v.dst_x = 0;
        v.dst_y = 0;
        v.dst_w = win_w;
        v.dst_h = win_h;
        v.scale_x = 1.0f;
        v.scale_y = 1.0f;
        bridge_gles_set_viewport_scaling(0, v.render_w, v.render_h, 0, 0, win_w, win_h);
        return;
    }

    v.scaling_active = true;
    float render_aspect = (float)v.render_w / (float)v.render_h;
    float win_aspect = (float)win_w / (float)win_h;

    if (win_aspect > render_aspect + 0.001f) {
        // Window is wider than target aspect ratio: pillarbox (black bars on left/right)
        v.dst_w = (int)(win_h * render_aspect + 0.5f);
        v.dst_h = win_h;
        v.dst_x = (win_w - v.dst_w) / 2;
        v.dst_y = 0;
    } else if (win_aspect < render_aspect - 0.001f) {
        // Window is taller than target aspect ratio: letterbox (black bars on top/bottom)
        v.dst_w = win_w;
        v.dst_h = (int)(win_w / render_aspect + 0.5f);
        v.dst_x = 0;
        v.dst_y = (win_h - v.dst_h) / 2;
    } else {
        // Aspect ratio matches exactly
        v.dst_x = 0;
        v.dst_y = 0;
        v.dst_w = win_w;
        v.dst_h = win_h;
    }

    v.scale_x = (float)v.dst_w / (float)v.render_w;
    v.scale_y = (float)v.dst_h / (float)v.render_h;

    bridge_gles_set_viewport_scaling(1, v.render_w, v.render_h, v.dst_x, v.dst_y, v.dst_w, v.dst_h);
    if (g_debug_mode) {
        printf("[+] Viewport scaling enabled: render=%dx%d -> window=%dx%d (dest: %d,%d %dx%d, scale: %.3fx%.3f)\n",
               v.render_w, v.render_h, win_w, win_h, v.dst_x, v.dst_y, v.dst_w, v.dst_h, v.scale_x, v.scale_y);
    }
}

void video_resize(SDL_Window *window) {
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(window, &w, &h);
    update_viewport_scaling(w, h);
}

void video_window_to_render(float &x, float &y) {
    if (g_video.scaling_active) {
        x = (x - (float)g_video.dst_x) / g_video.scale_x;
        y = (y - (float)g_video.dst_y) / g_video.scale_y;
    }
}

static SDL_Window *create_window(const char *title) {
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (g_config.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    auto create = [&]() {
        return SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                g_video.window_w, g_video.window_h, flags);
    };

    SDL_Window *window = create();

    // Requested MSAA level may be unsupported by the GPU/driver: step down until a pixel format works
    for (int samples = (g_config.msaa > 2) ? g_config.msaa / 2 : 0; !window && g_config.msaa > 0;
         samples = (samples > 2) ? samples / 2 : 0) {
        fprintf(stderr, "[!] %dx MSAA unsupported, retrying with %dx\n", g_config.msaa, samples);
        g_config.msaa = samples;
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples > 0 ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
        window = create();
    }
    return window;
}

/* Frame pacing strategy:
 *   iGPU:         swap=0 - wglSwapIntervalEXT(1) causes a 30fps stall under DWM;
 *                 DWM composition + software hybrid-sleep limiter gives tear-free 60fps.
 *   Optimus dGPU: same as iGPU - driver VSync unreliable over PCIe cross-adapter path.
 *   Desktop dGPU: swap=vsync ? 1 : 0 - driver VSync works correctly on a single GPU
 *                 directly wired to the display.
 * VSyncMode in config.ini: 0 = auto, 1 = force driver swap interval, 2 = force DWM flush pacing.
 * Auto uses the driver swap interval on discrete GPUs (including the dGPU of a hybrid laptop, where
 * the DWM-only path was observed to tear) and DWM pacing on integrated GPUs. */
static void resolve_frame_pacing(bool is_igpu) {
    int swap_interval = 0;
    if (g_config.vsync) {
        if (g_config.vsync_mode == 1) swap_interval = 1;
        else if (g_config.vsync_mode == 2) swap_interval = 0;
        else swap_interval = is_igpu ? 0 : 1;
    }
    if (SDL_GL_SetSwapInterval(swap_interval) < 0) {
        fprintf(stderr, "[-] Warning: SDL_GL_SetSwapInterval(%d) failed: %s\n", swap_interval, SDL_GetError());
    } else if (g_debug_mode) {
        printf("[+] VSync %s successfully (driver swap interval = %d, display = %d Hz)\n",
               g_config.vsync ? "enabled" : "disabled", swap_interval, g_video.display_hz);
    }
    g_video.swap_control = SDL_GL_GetSwapInterval();

    // VSync on means the display refresh paces the game and the FPS limit is ignored; VSync off means the
    // FPS limit paces it.
    if (!g_config.vsync) g_video.pacing = PACING_OFF;
    else if (g_video.swap_control > 0) g_video.pacing = PACING_DRIVER;
    else if (dwm_flush_available()) g_video.pacing = PACING_DWM;
    else g_video.pacing = PACING_SOFTWARE;
}

bool video_create(const char *title, SDL_Window **out_window, SDL_GLContext *out_context) {
    g_video.render_w = g_video.window_w = g_config.width;
    g_video.render_h = g_video.window_h = g_config.height;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, g_config.msaa > 0 ? 1 : 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, g_config.msaa > 0 ? g_config.msaa : 0);

    SDL_Window *window = create_window(title);
    if (!window) {
        fprintf(stderr, "[-] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) {
        fprintf(stderr, "[-] SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        return false;
    }
    *out_window = window;
    *out_context = context;

    // Physical backbuffer dimensions drive the resolution scaling
    video_resize(window);

    SDL_DisplayMode mode;
    if (SDL_GetCurrentDisplayMode(0, &mode) == 0 && mode.refresh_rate > 0) {
        g_video.display_hz = mode.refresh_rate;
    }

    g_video.gl_vendor = (const char*)glGetString(GL_VENDOR);
    g_video.gl_renderer = (const char*)glGetString(GL_RENDERER);
    const char *gl_version = (const char*)glGetString(GL_VERSION);
    if (g_debug_mode) {
        printf("[+] Host OpenGL: %s | %s | %s\n",
               g_video.gl_vendor ? g_video.gl_vendor : "Unknown",
               g_video.gl_renderer ? g_video.gl_renderer : "Unknown",
               gl_version ? gl_version : "Unknown");
    }

    const bool is_igpu = is_active_gpu_integrated(g_video.gl_vendor, g_video.gl_renderer);
    dwm_init();
    const SystemGpuTopology &topo = get_system_gpu_topology();

    // On Optimus/Enduro hybrid laptops the user may have forced the discrete GPU via GPUPreference=2 in config.ini.
    // If the registry preference took effect and the active context is on the dGPU, the dGPU renders but must copy
    // frames over PCIe to the iGPU for display, and the window framebuffer needs the offscreen path.
    g_video.hybrid_discrete_gpu = topo.is_hybrid_system && !is_igpu;
    if (g_video.hybrid_discrete_gpu && g_debug_mode) {
        printf("[+] Optimus/hybrid dGPU active (frames are copied to the display-attached iGPU).\n");
    }
    // NvOptimusEnablement=0 on this binary told the driver to use the iGPU for *this* launch. The registry key
    // written for GPUPreference=2 takes effect on the next launch.
    if (topo.is_hybrid_system && is_igpu && g_config.gpu_preference == 2) {
        printf("[!] GPUPreference=2 (High Performance GPU) is set but the integrated GPU is active. "
               "If the exe was started directly (not via the launcher), the registry preference applies on the NEXT launch.\n");
    }

    resolve_frame_pacing(is_igpu);

    int double_buffer = 0, samples = 0;
    SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER, &double_buffer);
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLEBUFFERS, &g_video.multisample_buffers);
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
    if (g_debug_mode) {
        printf("[+] Frame pacing: %s\n", pacing_mode_name(g_video.pacing));
        printf("[+] GL Attributes: DoubleBuffer=%d, MultiSampleBuffers=%d, Samples=%d, SwapControl=%d\n",
               double_buffer, g_video.multisample_buffers, samples, g_video.swap_control);
        const char *scanout = g_video.hybrid_discrete_gpu
            ? "Optimus Cross-Adapter dGPU (Software Frame Limiter / DWM Tear-Free)"
            : is_igpu ? "Display-Attached Integrated GPU (Direct Hardware Scanout / Tear-Free VSync)"
                      : "Display-Attached Discrete GPU (Direct Hardware Scanout / Driver VSync)";
        printf("[+] Display Topology: %s\n", scanout);
    }
    return true;
}

void video_init_rendering(void) {
    bridge_gles_init();

    // Hybrid-laptop dGPUs hand out a window framebuffer with no MSAA and an ignored swap interval. Render into our
    // own (multisampled) framebuffer instead and present it with one short, vblank-aligned blit.
    if (g_video.hybrid_discrete_gpu || (g_config.msaa > 0 && g_video.multisample_buffers == 0)) {
        int samples = bridge_gles_offscreen_init(g_video.render_w, g_video.render_h, g_config.msaa);
        if (samples >= 0) {
            g_video.offscreen = true;
            printf("[+] Offscreen framebuffer active (%dx%d, %dx MSAA)\n", g_video.render_w, g_video.render_h, samples);
        } else {
            fprintf(stderr, "[-] Offscreen framebuffer unavailable; using the window framebuffer directly.\n");
        }
    }
}
