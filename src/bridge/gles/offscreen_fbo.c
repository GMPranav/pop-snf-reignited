#include "gles_internal.h"
#include <string.h>

/* Presentation: viewport scaling / letterboxing and the offscreen framebuffer. */
/* Offscreen (multisampled) default framebuffer.
 * Some drivers (Optimus/hybrid dGPUs) hand out a window framebuffer with no MSAA and an ignored swap
 * interval. When enabled, the guest's "framebuffer 0" is redirected to an FBO at render resolution and
 * bridge_gles_present() resolves/scales it to the window in one short blit right before the swap. */
#define GL_FRAMEBUFFER_ 0x8D40
#define GL_READ_FRAMEBUFFER_ 0x8CA8
#define GL_DRAW_FRAMEBUFFER_ 0x8CA9
#define GL_RENDERBUFFER_ 0x8D41
#define GL_COLOR_ATTACHMENT0_ 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT_ 0x821A
#define GL_DEPTH24_STENCIL8_ 0x88F0
#define GL_RGBA8_ 0x8058
#define GL_MAX_SAMPLES_ 0x8D57
#define GL_FRAMEBUFFER_COMPLETE_ 0x8CD5
gles_offscreen_t g_off;

/* Framebuffer that holds the finished (single-sample) image */
GLuint off_display_fbo(void) {
    return (g_off.samples > 0) ? g_off.resolve_fbo : g_off.main_fbo;
}

/* Resolve the multisampled frame into the single-sample FBO; leaves the guest's framebuffer bound */
void off_resolve(void) {
    if (!g_off.active || g_off.samples <= 0 || !pfn_glBlitFramebuffer) return;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, g_off.main_fbo);
    pfn_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, g_off.resolve_fbo);
    pfn_glBlitFramebuffer(0, 0, g_off.w, g_off.h, 0, 0, g_off.w, g_off.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    pfn_glBindFramebuffer(GL_FRAMEBUFFER_, g_bound_fbo ? g_bound_fbo : g_off.main_fbo);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

static void off_destroy(void) {
    if (pfn_glBindFramebuffer) pfn_glBindFramebuffer(GL_FRAMEBUFFER_, 0);
    if (g_off.main_fbo && pfn_glDeleteFramebuffers) pfn_glDeleteFramebuffers(1, &g_off.main_fbo);
    if (g_off.resolve_fbo && pfn_glDeleteFramebuffers) pfn_glDeleteFramebuffers(1, &g_off.resolve_fbo);
    if (g_off.main_color_rb && pfn_glDeleteRenderbuffers) pfn_glDeleteRenderbuffers(1, &g_off.main_color_rb);
    if (g_off.main_depth_rb && pfn_glDeleteRenderbuffers) pfn_glDeleteRenderbuffers(1, &g_off.main_depth_rb);
    if (g_off.resolve_color_rb && pfn_glDeleteRenderbuffers) pfn_glDeleteRenderbuffers(1, &g_off.resolve_color_rb);
    memset(&g_off, 0, sizeof(g_off));
}

/* Creates the offscreen framebuffers and redirects framebuffer 0 to them. Returns the sample count in use
 * (0 = no MSAA) or -1 if the offscreen path could not be set up (the window framebuffer is then used as-is). */
int bridge_gles_offscreen_init(int w, int h, int samples) {
    if (!pfn_glGenFramebuffers || !pfn_glGenRenderbuffers || !pfn_glBindRenderbuffer || !pfn_glFramebufferRenderbuffer ||
        !pfn_glCheckFramebufferStatus || !pfn_glBlitFramebuffer || !pfn_glBindFramebuffer) {
        return -1;
    }
    GLint max_samples = 0;
    if (pfn_glGetIntegerv) pfn_glGetIntegerv(GL_MAX_SAMPLES_, &max_samples);
    if (samples > max_samples) samples = max_samples;
    if (samples < 2 || !pfn_glRenderbufferStorageMultisample) samples = 0;

    for (;;) {
        memset(&g_off, 0, sizeof(g_off));
        g_off.w = w; g_off.h = h; g_off.samples = samples;

        pfn_glGenFramebuffers(1, &g_off.main_fbo);
        pfn_glGenRenderbuffers(1, &g_off.main_color_rb);
        pfn_glGenRenderbuffers(1, &g_off.main_depth_rb);
        pfn_glBindRenderbuffer(GL_RENDERBUFFER_, g_off.main_color_rb);
        if (samples > 0) pfn_glRenderbufferStorageMultisample(GL_RENDERBUFFER_, samples, GL_RGBA8_, w, h);
        else             pfn_glRenderbufferStorage(GL_RENDERBUFFER_, GL_RGBA8_, w, h);
        pfn_glBindRenderbuffer(GL_RENDERBUFFER_, g_off.main_depth_rb);
        if (samples > 0) pfn_glRenderbufferStorageMultisample(GL_RENDERBUFFER_, samples, GL_DEPTH24_STENCIL8_, w, h);
        else             pfn_glRenderbufferStorage(GL_RENDERBUFFER_, GL_DEPTH24_STENCIL8_, w, h);
        pfn_glBindFramebuffer(GL_FRAMEBUFFER_, g_off.main_fbo);
        pfn_glFramebufferRenderbuffer(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_RENDERBUFFER_, g_off.main_color_rb);
        pfn_glFramebufferRenderbuffer(GL_FRAMEBUFFER_, GL_DEPTH_STENCIL_ATTACHMENT_, GL_RENDERBUFFER_, g_off.main_depth_rb);
        int ok = (pfn_glCheckFramebufferStatus(GL_FRAMEBUFFER_) == GL_FRAMEBUFFER_COMPLETE_);

        if (ok && samples > 0) {
            pfn_glGenFramebuffers(1, &g_off.resolve_fbo);
            pfn_glGenRenderbuffers(1, &g_off.resolve_color_rb);
            pfn_glBindRenderbuffer(GL_RENDERBUFFER_, g_off.resolve_color_rb);
            pfn_glRenderbufferStorage(GL_RENDERBUFFER_, GL_RGBA8_, w, h);
            pfn_glBindFramebuffer(GL_FRAMEBUFFER_, g_off.resolve_fbo);
            pfn_glFramebufferRenderbuffer(GL_FRAMEBUFFER_, GL_COLOR_ATTACHMENT0_, GL_RENDERBUFFER_, g_off.resolve_color_rb);
            ok = (pfn_glCheckFramebufferStatus(GL_FRAMEBUFFER_) == GL_FRAMEBUFFER_COMPLETE_);
        }
        if (ok) break;

        off_destroy();
        if (samples == 0) return -1;
        samples = (samples > 2) ? samples / 2 : 0;   /* step down 8 -> 4 -> 2 -> off */
    }

    g_off.active = 1;
    pfn_glBindFramebuffer(GL_FRAMEBUFFER_, g_off.main_fbo);
    return g_off.samples;
}

/* Viewport scaling state (for scaling lower render resolutions to fullscreen / window) */
gles_scaling_t g_scaling = { 0, 1280, 720, 0, 0, 1920, 1080, 1.0f, 1.0f };

void bridge_gles_set_viewport_scaling(int enabled, int render_w, int render_h,
                                      int dst_x, int dst_y, int dst_w, int dst_h) {
    g_scaling.enabled = enabled;
    g_scaling.render_w      = (render_w > 0) ? render_w : 1280;
    g_scaling.render_h      = (render_h > 0) ? render_h : 720;
    g_scaling.dst_x         = dst_x;
    g_scaling.dst_y         = dst_y;
    g_scaling.dst_w         = dst_w;
    g_scaling.dst_h         = dst_h;
    if (enabled && g_scaling.render_w > 0 && g_scaling.render_h > 0) {
        g_scaling.scale_x = (float)dst_w / (float)g_scaling.render_w;
        g_scaling.scale_y = (float)dst_h / (float)g_scaling.render_h;
    } else {
        g_scaling.scale_x = 1.0f;
        g_scaling.scale_y = 1.0f;
    }
}

void bridge_gles_render_letterbox_bars(int window_w, int window_h) {
    if (!g_scaling.enabled || (g_scaling.dst_x <= 0 && g_scaling.dst_y <= 0)) return;
    if (!pfn_glScissor || !pfn_glClear) return;

    glEnable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    if (g_scaling.dst_x > 0) {
        // Left pillarbox bar
        pfn_glScissor(0, 0, g_scaling.dst_x, window_h);
        pfn_glClear(GL_COLOR_BUFFER_BIT);
        // Right pillarbox bar
        pfn_glScissor(g_scaling.dst_x + g_scaling.dst_w, 0, window_w - (g_scaling.dst_x + g_scaling.dst_w), window_h);
        pfn_glClear(GL_COLOR_BUFFER_BIT);
    }
    if (g_scaling.dst_y > 0) {
        // Bottom letterbox bar
        pfn_glScissor(0, 0, window_w, g_scaling.dst_y);
        pfn_glClear(GL_COLOR_BUFFER_BIT);
        // Top letterbox bar
        pfn_glScissor(0, g_scaling.dst_y + g_scaling.dst_h, window_w, window_h - (g_scaling.dst_y + g_scaling.dst_h));
        pfn_glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
}

/* Copies the finished offscreen frame to the window (scaled / letterboxed). Call right before the swap. */
void bridge_gles_present(int window_w, int window_h) {
    if (!g_off.active) return;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);

    off_resolve();

    int dx = g_scaling.dst_x, dy = g_scaling.dst_y, dw = g_scaling.dst_w, dh = g_scaling.dst_h;
    if (!g_scaling.enabled) { dx = 0; dy = 0; dw = window_w; dh = window_h; }

    pfn_glBindFramebuffer(GL_DRAW_FRAMEBUFFER_, 0);
    if (dx > 0 || dy > 0 || dw < window_w || dh < window_h) {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);   /* letterbox / pillarbox bars */
    }
    pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, off_display_fbo());
    pfn_glBlitFramebuffer(0, 0, g_off.w, g_off.h, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT,
                          (dw == g_off.w && dh == g_off.h) ? GL_NEAREST : GL_LINEAR);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

/* Re-binds the guest's framebuffer after the swap */
void bridge_gles_begin_frame(void) {
    if (!g_off.active) return;
    pfn_glBindFramebuffer(GL_FRAMEBUFFER_, g_bound_fbo ? g_bound_fbo : g_off.main_fbo);
}
