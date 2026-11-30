#include "gles_internal.h"
#include "common/bmp_writer.h"
#include <stdio.h>
#include <stdlib.h>

void bridge_gles_save_screenshot(const char *filename, int w, int h) {
    int off_screenshot = g_off.active && g_bound_fbo == 0;
    if (off_screenshot) {
        /* Capture the offscreen frame at render resolution */
        w = g_off.w;
        h = g_off.h;
        off_resolve();
        pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, off_display_fbo());
    }
    if (!pfn_glReadPixels) {
        printf("[-] Screenshot failed: glReadPixels not loaded\n");
        return;
    }
    uint8_t *rgba = (uint8_t*)calloc(w * h, 4);
    if (!rgba) return;

    GLint cur_fbo = 0;
    if (pfn_glGetIntegerv) pfn_glGetIntegerv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &cur_fbo);

    if (pfn_glPixelStorei) pfn_glPixelStorei(0x0D05 /* GL_PACK_ALIGNMENT */, 1);
    pfn_glReadPixels(0, 0, w, h, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, rgba);

    if (off_screenshot) pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, g_off.main_fbo);

    GLenum err = pfn_glGetError ? pfn_glGetError() : 0;
    if (err != 0) {
        printf("[-] glReadPixels error: 0x%04X (fbo=%d)\n", err, cur_fbo);
    }

    uint64_t sum_rgb = 0;
    uint32_t non_black_px = 0;
    uint8_t min_c = 255, max_c = 0;
    for (int i = 0; i < w * h; ++i) {
        uint8_t r = rgba[i * 4 + 0];
        uint8_t g = rgba[i * 4 + 1];
        uint8_t b = rgba[i * 4 + 2];
        if (r > 0 || g > 0 || b > 0) non_black_px++;
        sum_rgb += (uint64_t)r + g + b;
        if (r < min_c) min_c = r;
        if (r > max_c) max_c = r;
        if (g < min_c) min_c = g;
        if (g > max_c) max_c = g;
        if (b < min_c) min_c = b;
        if (b > max_c) max_c = b;
    }
    if (s_gles_debug_mode) {
        printf("[+] Screenshot check '%s': non-black px = %u / %d, sum_rgb = %llu, min=%u max=%u (fbo=%d)\n",
               filename, non_black_px, w * h, (unsigned long long)sum_rgb, min_c, max_c, cur_fbo);
    }

    if (bmp_write_rgba(filename, w, h, rgba)) {
        if (s_gles_debug_mode) {
            printf("[+] Saved screenshot to %s (%dx%d)\n", filename, w, h);
        }
    }
    free(rgba);
}
