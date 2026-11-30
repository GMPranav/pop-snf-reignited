#include "gles/gles_internal.h"
#include "gles/etc1_decode.h"
#include "gles/shader_translate.h"
#include "mods/soft_mods.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GL_ETC1_RGB8_OES 0x8D64

/* Telemetry counters */
static uint32_t g_draw_arrays_calls = 0;
static uint32_t g_draw_elements_calls = 0;
static uint32_t g_clear_calls = 0;
uint32_t g_bound_fbo = 0;


int s_gles_debug_mode = 0;
void bridge_gles_set_debug_mode(int enabled) {
    s_gles_debug_mode = enabled;
}

int bridge_gles_init(void) {
    gles_load_procs();

    if (pfn_glEnable) {
        pfn_glEnable(0x809D /* GL_MULTISAMPLE */);
    }

    if (s_gles_debug_mode) {
        printf("[+] bridge_gles: OpenGL function pointers initialized (8x MSAA + AF enabled)\n");
    }
    return 1;
}

#define G_PTR(addr) ((addr) ? (img->mem + (addr)) : NULL)
#define READ_STACK(idx) (*(uint32_t*)(img->mem + sp + (idx) * 4))

static uint32_t wrap_glActiveTexture(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glActiveTexture) pfn_glActiveTexture(r0);
    return 0;
}
static uint32_t wrap_glAttachShader(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glAttachShader) pfn_glAttachShader(r0, r1);
    return 0;
}
static uint32_t wrap_glBindAttribLocation(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBindAttribLocation) pfn_glBindAttribLocation(r0, r1, (const GLchar*)G_PTR(r2));
    return 0;
}
static uint32_t wrap_glBindBuffer(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBindBuffer) pfn_glBindBuffer(r0, r1);
    return 0;
}
static uint32_t wrap_glBindFramebuffer(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    g_bound_fbo = r1;
    if (pfn_glBindFramebuffer) pfn_glBindFramebuffer(r0, (r1 == 0 && g_off.active) ? g_off.main_fbo : r1);
    return 0;
}
static uint32_t wrap_glBindRenderbuffer(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBindRenderbuffer) pfn_glBindRenderbuffer(r0, r1);
    return 0;
}
static uint32_t wrap_glBindTexture(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBindTexture) pfn_glBindTexture(r0, r1);
    return 0;
}
static uint32_t wrap_glBlendFunc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBlendFunc) pfn_glBlendFunc(r0, r1);
    return 0;
}
static uint32_t wrap_glBufferData(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBufferData) pfn_glBufferData(r0, r1, G_PTR(r2), r3);
    return 0;
}
static uint32_t wrap_glBufferSubData(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glBufferSubData) pfn_glBufferSubData(r0, r1, r2, G_PTR(r3));
    return 0;
}
static uint32_t wrap_glCheckFramebufferStatus(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return pfn_glCheckFramebufferStatus ? pfn_glCheckFramebufferStatus(r0) : 0x8CD5 /* GL_FRAMEBUFFER_COMPLETE */;
}
static uint32_t wrap_glClear(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    g_clear_calls++;
    if (pfn_glClear) pfn_glClear(r0);
    return 0;
}
static uint32_t wrap_glClearColor(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float c[4];
    memcpy(&c[0], &r0, 4); memcpy(&c[1], &r1, 4); memcpy(&c[2], &r2, 4); memcpy(&c[3], &r3, 4);
    if (s_gles_debug_mode) {
        static int s_cc_logged = 0;
        if (s_cc_logged++ < 5) {
            printf("[GL] glClearColor(%.3f, %.3f, %.3f, %.3f)\n", c[0], c[1], c[2], c[3]);
        }
    }
    if (pfn_glClearColor) pfn_glClearColor(c[0], c[1], c[2], c[3]);
    return 0;
}
static uint32_t wrap_glClearDepthf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float d;
    memcpy(&d, &r0, 4);
    if (pfn_glClearDepthf) pfn_glClearDepthf(d);
    return 0;
}
static uint32_t wrap_glClearStencil(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glClearStencil) pfn_glClearStencil(r0);
    return 0;
}
static uint32_t wrap_glColorMask(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glColorMask) pfn_glColorMask(r0, r1, r2, r3);
    return 0;
}
static uint32_t wrap_glCompileShader(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glCompileShader) {
        pfn_glCompileShader(r0);
        if (pfn_glGetShaderiv) {
            GLint compiled = 0;
            pfn_glGetShaderiv(r0, 0x8B81 /* GL_COMPILE_STATUS */, &compiled);
            if (!compiled && pfn_glGetShaderInfoLog) {
                char log[1024];
                GLsizei len = 0;
                pfn_glGetShaderInfoLog(r0, sizeof(log), &len, log);
                fprintf(stderr, "[-] Shader %u compile FAILED: %s\n", r0, log);
            }
        }
    }
    return 0;
}

static uint32_t wrap_glCompressedTexImage2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLenum target = r0;
    GLint level = r1;
    GLenum internalformat = r2;
    GLsizei w = r3;
    GLsizei h = READ_STACK(0);
    GLint border = READ_STACK(1);
    GLsizei imageSize = READ_STACK(2);
    const void *data = G_PTR(READ_STACK(3));

    /* Software ETC1 decompression fallback for Desktop OpenGL */
    if (internalformat == GL_ETC1_RGB8_OES) {
        if (s_gles_debug_mode) {
            static int s_etc1_logged = 0;
            if (s_etc1_logged++ < 5) {
                fprintf(stderr, "[GL] Decoding ETC1 texture in software: %dx%d (%d bytes)\n", w, h, imageSize);
            }
        }
        if (data && w > 0 && h > 0) {
            uint8_t *rgb = etc1_decode_image((const uint8_t*)data, w, h);
            if (rgb) {
                if (pfn_glTexImage2D) {
                    pfn_glTexImage2D(target, level, 0x1907 /* GL_RGB */, w, h, border, 0x1907 /* GL_RGB */, 0x1401 /* GL_UNSIGNED_BYTE */, rgb);
                }
                free(rgb);
                return 0;
            }
        }
    }

    soft_mods_patch_compressed_texture((int)level, (int)w, (int)h, (int)imageSize, (void*)data);

    if (pfn_glCompressedTexImage2D) pfn_glCompressedTexImage2D(target, level, internalformat, w, h, border, imageSize, data);
    return 0;
}
static uint32_t wrap_glCopyTexImage2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint y = (GLint)READ_STACK(0);
    GLsizei w = (GLsizei)READ_STACK(1);
    GLsizei h = (GLsizei)READ_STACK(2);
    GLint border = (GLint)READ_STACK(3);
    if (pfn_glCopyTexImage2D) pfn_glCopyTexImage2D(r0, r1, r2, (GLint)r3, y, w, h, border);
    return 0;
}
static uint32_t wrap_glCopyTexSubImage2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint x = (GLint)READ_STACK(0);
    GLint y = (GLint)READ_STACK(1);
    GLsizei w = (GLsizei)READ_STACK(2);
    GLsizei h = (GLsizei)READ_STACK(3);
    if (pfn_glCopyTexSubImage2D) pfn_glCopyTexSubImage2D(r0, r1, r2, r3, x, y, w, h);
    return 0;
}
static uint32_t wrap_glCreateProgram(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return pfn_glCreateProgram ? pfn_glCreateProgram() : 0;
}
static uint32_t wrap_glCreateShader(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return pfn_glCreateShader ? pfn_glCreateShader(r0) : 0;
}
static uint32_t wrap_glCullFace(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glCullFace) pfn_glCullFace(r0);
    return 0;
}
static uint32_t wrap_glDeleteBuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteBuffers) pfn_glDeleteBuffers(r0, (const GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glDeleteFramebuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteFramebuffers) pfn_glDeleteFramebuffers(r0, (const GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glDeleteProgram(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteProgram) pfn_glDeleteProgram(r0);
    return 0;
}
static uint32_t wrap_glDeleteRenderbuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteRenderbuffers) pfn_glDeleteRenderbuffers(r0, (const GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glDeleteShader(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteShader) pfn_glDeleteShader(r0);
    return 0;
}
static uint32_t wrap_glDeleteTextures(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDeleteTextures) pfn_glDeleteTextures(r0, (const GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glDepthFunc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDepthFunc) pfn_glDepthFunc(r0);
    return 0;
}
static uint32_t wrap_glDepthMask(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDepthMask) pfn_glDepthMask(r0);
    return 0;
}
static int s_blend_enabled = 0;
static uint32_t wrap_glDisable(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 == 0x0BE2 /* GL_BLEND */) s_blend_enabled = 0;
    if (pfn_glDisable) pfn_glDisable(r0);
    return 0;
}
static uint32_t wrap_glDisableVertexAttribArray(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glDisableVertexAttribArray) pfn_glDisableVertexAttribArray(r0);
    return 0;
}
static uint32_t wrap_glDrawArrays(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    g_draw_arrays_calls++;
    if (pfn_glDrawArrays) pfn_glDrawArrays(r0, r1, r2);
    return 0;
}
static uint32_t wrap_glDrawElements(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    g_draw_elements_calls++;
    /* Workaround for untextured preview placeholder in the in-game store:
     * When inspecting store props (e.g. store_props_preview_background_Plane002), the original
     * Android engine submits an untextured 12-index quad without blending enabled if the dynamic
     * render-to-texture preview has not finished loading or fails to bind. Drawing it would obscure
     * the store chamber with an opaque solid quad. Dropping this specific draw call allows the
     * backdrop wallpaper to remain cleanly visible. */
    if (r1 == 12 && !s_blend_enabled) {
        GLint fbo = 0, tex = 0;
        if (pfn_glGetIntegerv) {
            pfn_glGetIntegerv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &fbo);
            pfn_glGetIntegerv(0x8069 /* GL_TEXTURE_BINDING_2D */, &tex);
        }
        if (fbo == 0 && tex == 0) {
            return 0;
        }
    }
    GLint bound_ibo = 0;
    if (pfn_glGetIntegerv) pfn_glGetIntegerv(0x8895 /* GL_ELEMENT_ARRAY_BUFFER_BINDING */, &bound_ibo);
    const void *indices = bound_ibo ? (const void*)(uintptr_t)r3 : G_PTR(r3);
    if (pfn_glDrawElements) pfn_glDrawElements(r0, r1, r2, indices);
    return 0;
}
static uint32_t wrap_glEnable(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (r0 == 0x0BE2 /* GL_BLEND */) s_blend_enabled = 1;
    if (pfn_glEnable) pfn_glEnable(r0);
    return 0;
}
static uint32_t wrap_glEnableVertexAttribArray(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glEnableVertexAttribArray) pfn_glEnableVertexAttribArray(r0);
    return 0;
}
static uint32_t wrap_glFinish(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glFinish) pfn_glFinish();
    return 0;
}
static uint32_t wrap_glFlush(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glFlush) pfn_glFlush();
    return 0;
}
static uint32_t wrap_glFramebufferRenderbuffer(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glFramebufferRenderbuffer) pfn_glFramebufferRenderbuffer(r0, r1, r2, r3);
    return 0;
}
static uint32_t wrap_glFramebufferTexture2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint level = READ_STACK(0);
    if (pfn_glFramebufferTexture2D) pfn_glFramebufferTexture2D(r0, r1, r2, r3, level);
    return 0;
}
static uint32_t wrap_glGenBuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGenBuffers) pfn_glGenBuffers(r0, (GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glGenFramebuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGenFramebuffers) pfn_glGenFramebuffers(r0, (GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glGenRenderbuffers(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGenRenderbuffers) pfn_glGenRenderbuffers(r0, (GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glGenTextures(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGenTextures) pfn_glGenTextures(r0, (GLuint*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glGetIntegerv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetIntegerv) pfn_glGetIntegerv(r0, (GLint*)G_PTR(r1));
    if (g_off.active && (r0 == 0x8CA6 || r0 == 0x8CAA /* draw/read framebuffer binding */) && r1) {
        GLint *out = (GLint*)G_PTR(r1);
        if ((GLuint)*out == g_off.main_fbo) *out = 0;   /* the guest must keep seeing the window as framebuffer 0 */
    }
    return 0;
}
static uint32_t wrap_glGetProgramInfoLog(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetProgramInfoLog) pfn_glGetProgramInfoLog(r0, r1, (GLsizei*)G_PTR(r2), (GLchar*)G_PTR(r3));
    return 0;
}
static uint32_t wrap_glGetProgramiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetProgramiv) pfn_glGetProgramiv(r0, r1, (GLint*)G_PTR(r2));
    return 0;
}
static uint32_t wrap_glGetShaderInfoLog(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetShaderInfoLog) pfn_glGetShaderInfoLog(r0, r1, (GLsizei*)G_PTR(r2), (GLchar*)G_PTR(r3));
    return 0;
}
static uint32_t wrap_glGetShaderiv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetShaderiv) pfn_glGetShaderiv(r0, r1, (GLint*)G_PTR(r2));
    return 0;
}
static uint32_t wrap_glGetBufferParameteriv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetBufferParameteriv && r2) pfn_glGetBufferParameteriv(r0, r1, (GLint*)G_PTR(r2));
    return 0;
}
static uint32_t wrap_glGetFloatv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glGetFloatv) pfn_glGetFloatv(r0, (GLfloat*)G_PTR(r1));
    return 0;
}
static uint32_t wrap_glGetString(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    const char *str = (const char*)(pfn_glGetString ? pfn_glGetString(r0) : NULL);
    uint32_t slot_addr = 0;
    uint32_t slot_size = GUEST_GL_STRING_SIZE;
    const char *fallback = "";
    static char ext_buf[GUEST_GL_EXTENSIONS_SIZE];

    if (r0 == 0x1F00 /* GL_VENDOR */) {
        slot_addr = GUEST_GL_VENDOR_ADDR;
        fallback = "NVIDIA Corporation";
    } else if (r0 == 0x1F01 /* GL_RENDERER */) {
        slot_addr = GUEST_GL_RENDERER_ADDR;
        fallback = "GeForce GTX";
    } else if (r0 == 0x1F02 /* GL_VERSION */) {
        slot_addr = GUEST_GL_VERSION_ADDR;
        str = "OpenGL ES 2.0"; /* the guest is always told it runs on OpenGL ES 2.0 */
    } else if (r0 == 0x1F03 /* GL_EXTENSIONS */) {
        slot_addr = GUEST_GL_EXTENSIONS_ADDR;
        slot_size = 8001; /* the guest has always been given at most 8000 characters */
        _Static_assert(8001 <= GUEST_GL_EXTENSIONS_SIZE, "extension string does not fit its guest slot");
        snprintf(ext_buf, sizeof(ext_buf),
            "GL_OES_compressed_ETC1_RGB8_texture "
            "GL_OES_depth24 "
            "GL_OES_packed_depth_stencil "
            "GL_OES_depth_texture "
            "GL_OES_standard_derivatives "
            "GL_OES_rgb8_rgba8 "
            "GL_OES_texture_npot "
            "GL_OES_mapbuffer "
            "GL_EXT_texture_format_BGRA8888 "
            "GL_EXT_texture_filter_anisotropic "
            "GL_EXT_texture_compression_dxt1 "
            "GL_EXT_texture_compression_s3tc "
            "%s", str ? str : "");
        str = ext_buf;
    }
    if (!slot_addr) return 0;

    const char *chosen = str ? str : fallback;
    size_t len = strlen(chosen);
    if (len > slot_size - 1) len = slot_size - 1;
    memcpy(img->mem + slot_addr, chosen, len);
    img->mem[slot_addr + len] = '\0';
    return slot_addr;
}
static uint32_t wrap_glGetUniformLocation(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    return pfn_glGetUniformLocation ? pfn_glGetUniformLocation(r0, (const GLchar*)G_PTR(r1)) : -1;
}
static uint32_t wrap_glLinkProgram(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glLinkProgram) {
        pfn_glLinkProgram(r0);
        if (pfn_glGetProgramiv) {
            GLint linked = 0;
            pfn_glGetProgramiv(r0, 0x8B82 /* GL_LINK_STATUS */, &linked);
            if (!linked && pfn_glGetProgramInfoLog) {
                char log[1024];
                GLsizei len = 0;
                pfn_glGetProgramInfoLog(r0, sizeof(log), &len, log);
                fprintf(stderr, "[-] Program %u link FAILED: %s\n", r0, log);
            }
        }
    }
    return 0;
}
static uint32_t wrap_glPixelStorei(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glPixelStorei) pfn_glPixelStorei(r0, r1);
    return 0;
}
static uint32_t wrap_glPolygonOffset(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float f, u;
    memcpy(&f, &r0, 4); memcpy(&u, &r1, 4);
    if (pfn_glPolygonOffset) pfn_glPolygonOffset(f, u);
    return 0;
}
static uint32_t wrap_glReadPixels(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLsizei w = r2, h = r3;
    GLenum fmt = READ_STACK(0);
    GLenum type = READ_STACK(1);
    void *pixels = G_PTR(READ_STACK(2));
    if (g_off.active && g_bound_fbo == 0) {
        /* Reading the "window" while it is redirected to the offscreen FBO: read the resolved copy */
        off_resolve();
        pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, off_display_fbo());
        if (pfn_glReadPixels) pfn_glReadPixels(r0, r1, w, h, fmt, type, pixels);
        pfn_glBindFramebuffer(GL_READ_FRAMEBUFFER_, g_off.main_fbo);
        return 0;
    }
    if (pfn_glReadPixels) pfn_glReadPixels(r0, r1, w, h, fmt, type, pixels);
    return 0;
}
static uint32_t wrap_glRenderbufferStorage(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glRenderbufferStorage) pfn_glRenderbufferStorage(r0, r1, r2, r3);
    return 0;
}

static uint32_t wrap_glScissor(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint x = (GLint)r0;
    GLint y = (GLint)r1;
    GLsizei w = (GLsizei)r2;
    GLsizei h = (GLsizei)r3;

    if (g_bound_fbo == 0 && g_scaling.enabled && !g_off.active) {
        if (w > 0 && h > 0) {
            x = g_scaling.dst_x + (GLint)(x * g_scaling.scale_x + 0.5f);
            y = g_scaling.dst_y + (GLint)(y * g_scaling.scale_y + 0.5f);
            w = (GLsizei)(w * g_scaling.scale_x + 0.5f);
            h = (GLsizei)(h * g_scaling.scale_y + 0.5f);
        }
    }
    if (pfn_glScissor) pfn_glScissor(x, y, w, h);
    return 0;
}

static uint32_t wrap_glShaderSource(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLsizei count = r1;
    const uint32_t *guest_ptrs = (const uint32_t*)G_PTR(r2);
    const GLint *lengths = (const GLint*)G_PTR(r3);
    if (!guest_ptrs || count <= 0) return 0;

    size_t total_len = 0;
    for (GLsizei i = 0; i < count; ++i) {
        const char *s = (const char*)G_PTR(guest_ptrs[i]);
        if (s) {
            GLint len = lengths ? lengths[i] : -1;
            total_len += (len >= 0) ? (size_t)len : strlen(s);
        }
    }

    char *combined = (char*)malloc(total_len + 1);
    if (!combined) return 0;
    size_t offset = 0;
    for (GLsizei i = 0; i < count; ++i) {
        const char *s = (const char*)G_PTR(guest_ptrs[i]);
        if (s) {
            GLint len = lengths ? lengths[i] : -1;
            size_t slen = (len >= 0) ? (size_t)len : strlen(s);
            memcpy(combined + offset, s, slen);
            offset += slen;
        }
    }
    combined[offset] = '\0';

    char *translated = translate_gles_shader(combined, (GLint)offset);
    free(combined);

    if (translated) {
        const char *src_ptr = translated;
        GLint trans_len = (GLint)strlen(translated);
        if (pfn_glShaderSource) pfn_glShaderSource(r0, 1, &src_ptr, &trans_len);
        free(translated);
    }
    return 0;
}
static uint32_t wrap_glStencilFunc(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glStencilFunc) pfn_glStencilFunc(r0, r1, r2);
    return 0;
}
static uint32_t wrap_glStencilMask(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glStencilMask) pfn_glStencilMask(r0);
    return 0;
}
static uint32_t wrap_glStencilOp(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glStencilOp) pfn_glStencilOp(r0, r1, r2);
    return 0;
}
static uint32_t wrap_glTexImage2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLsizei w = r3;
    GLsizei h = READ_STACK(0);
    GLint border = READ_STACK(1);
    GLenum fmt = READ_STACK(2);
    GLenum type = READ_STACK(3);
    const void *pixels = G_PTR(READ_STACK(4));
    if (s_gles_debug_mode) {
        static int s_tex_logged = 0;
        if (s_tex_logged++ < 50) {
            printf("[GL] glTexImage2D target=0x%X level=%d intfmt=0x%X w=%d h=%d fmt=0x%X type=0x%X pix=%p\n",
                   r0, r1, r2, w, h, fmt, type, pixels);
        }
    }
    if (pfn_glTexImage2D) pfn_glTexImage2D(r0, r1, r2, w, h, border, fmt, type, pixels);
    return 0;
}
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
float g_max_anisotropy = 16.0f;

static uint32_t wrap_glTexParameteri(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glTexParameteri) pfn_glTexParameteri(r0, r1, r2);
    if (g_max_anisotropy > 1.0f && r0 == 0x0DE1 /* GL_TEXTURE_2D */ && r1 == 0x2801 /* GL_TEXTURE_MIN_FILTER */) {
        if (pfn_glTexParameterf) {
            pfn_glTexParameterf(r0, GL_TEXTURE_MAX_ANISOTROPY_EXT, g_max_anisotropy);
        }
    }
    return 0;
}

static uint32_t wrap_glTexParameterf(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float param;
    memcpy(&param, &r2, 4);
    if (pfn_glTexParameterf) pfn_glTexParameterf(r0, r1, param);
    return 0;
}
static uint32_t wrap_glTexSubImage2D(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint xoff = r2, yoff = r3;
    GLsizei w = READ_STACK(0);
    GLsizei h = READ_STACK(1);
    GLenum fmt = READ_STACK(2);
    GLenum type = READ_STACK(3);
    const void *pixels = G_PTR(READ_STACK(4));
    if (pfn_glTexSubImage2D) pfn_glTexSubImage2D(r0, r1, xoff, yoff, w, h, fmt, type, pixels);
    return 0;
}
static uint32_t wrap_glUniform1i(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glUniform1i) pfn_glUniform1i(r0, r1);
    return 0;
}
static uint32_t wrap_glUniform4f(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    float v[4];
    memcpy(&v[0], &r1, 4); memcpy(&v[1], &r2, 4); memcpy(&v[2], &r3, 4);
    uint32_t s0 = READ_STACK(0); memcpy(&v[3], &s0, 4);
    if (pfn_glUniform4f) pfn_glUniform4f(r0, v[0], v[1], v[2], v[3]);
    return 0;
}
static uint32_t wrap_glUniform4fv(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glUniform4fv) pfn_glUniform4fv(r0, r1, (const GLfloat*)G_PTR(r2));
    return 0;
}
static uint32_t wrap_glUseProgram(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glUseProgram) pfn_glUseProgram(r0);
    return 0;
}
static uint32_t wrap_glValidateProgram(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    if (pfn_glValidateProgram) pfn_glValidateProgram(r0);
    return 0;
}
static uint32_t wrap_glVertexAttribPointer(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLuint index = r0;
    GLint size = (GLint)r1;
    GLenum type = (GLenum)r2;
    GLboolean norm = (GLboolean)r3;
    GLsizei stride = (GLsizei)READ_STACK(0);
    const void *ptr = (const void*)(uintptr_t)READ_STACK(1);
    GLint bound_vbo = 0;
    if (pfn_glGetIntegerv) pfn_glGetIntegerv(0x8894 /* GL_ARRAY_BUFFER_BINDING */, &bound_vbo);
    if (!bound_vbo && ptr != NULL) {
        ptr = G_PTR((uint32_t)(uintptr_t)ptr);
    }
    if (pfn_glVertexAttribPointer) pfn_glVertexAttribPointer(index, size, type, norm, stride, ptr);
    return 0;
}
static uint32_t wrap_glViewport(elf32_image_t *img, uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3, uint32_t sp) {
    GLint x = (GLint)r0;
    GLint y = (GLint)r1;
    GLsizei w = (GLsizei)r2;
    GLsizei h = (GLsizei)r3;

    if (g_bound_fbo == 0 && g_scaling.enabled && !g_off.active) {
        if (w > 0 && h > 0) {
            x = g_scaling.dst_x + (GLint)(x * g_scaling.scale_x + 0.5f);
            y = g_scaling.dst_y + (GLint)(y * g_scaling.scale_y + 0.5f);
            w = (GLsizei)(w * g_scaling.scale_x + 0.5f);
            h = (GLsizei)(h * g_scaling.scale_y + 0.5f);
        }
    }

    if (s_gles_debug_mode) {
        static int s_vp_logged = 0;
        if (s_vp_logged++ < 10) {
            printf("[GL] glViewport(x=%d, y=%d, w=%d, h=%d)%s\n",
                   x, y, w, h, (g_bound_fbo == 0 && g_scaling.enabled && !g_off.active) ? " [SCALED]" : "");
        }
    }
    if (pfn_glViewport) pfn_glViewport(x, y, w, h);
    return 0;
}

struct GlesDispatch {
    const char *name;
    svc_handler_fn fn;
};

static const struct GlesDispatch s_gles_table[] = {
    {"glActiveTexture", wrap_glActiveTexture},
    {"glAttachShader", wrap_glAttachShader},
    {"glBindAttribLocation", wrap_glBindAttribLocation},
    {"glBindBuffer", wrap_glBindBuffer},
    {"glBindFramebuffer", wrap_glBindFramebuffer},
    {"glBindRenderbuffer", wrap_glBindRenderbuffer},
    {"glBindTexture", wrap_glBindTexture},
    {"glBlendFunc", wrap_glBlendFunc},
    {"glBufferData", wrap_glBufferData},
    {"glBufferSubData", wrap_glBufferSubData},
    {"glCheckFramebufferStatus", wrap_glCheckFramebufferStatus},
    {"glClear", wrap_glClear},
    {"glClearColor", wrap_glClearColor},
    {"glClearDepthf", wrap_glClearDepthf},
    {"glClearStencil", wrap_glClearStencil},
    {"glColorMask", wrap_glColorMask},
    {"glCompileShader", wrap_glCompileShader},
    {"glCompressedTexImage2D", wrap_glCompressedTexImage2D},
    {"glCopyTexImage2D", wrap_glCopyTexImage2D},
    {"glCopyTexSubImage2D", wrap_glCopyTexSubImage2D},
    {"glCreateProgram", wrap_glCreateProgram},
    {"glCreateShader", wrap_glCreateShader},
    {"glCullFace", wrap_glCullFace},
    {"glDeleteBuffers", wrap_glDeleteBuffers},
    {"glDeleteFramebuffers", wrap_glDeleteFramebuffers},
    {"glDeleteProgram", wrap_glDeleteProgram},
    {"glDeleteRenderbuffers", wrap_glDeleteRenderbuffers},
    {"glDeleteShader", wrap_glDeleteShader},
    {"glDeleteTextures", wrap_glDeleteTextures},
    {"glDepthFunc", wrap_glDepthFunc},
    {"glDepthMask", wrap_glDepthMask},
    {"glDisable", wrap_glDisable},
    {"glDisableVertexAttribArray", wrap_glDisableVertexAttribArray},
    {"glDrawArrays", wrap_glDrawArrays},
    {"glDrawElements", wrap_glDrawElements},
    {"glEnable", wrap_glEnable},
    {"glEnableVertexAttribArray", wrap_glEnableVertexAttribArray},
    {"glFinish", wrap_glFinish},
    {"glFlush", wrap_glFlush},
    {"glFramebufferRenderbuffer", wrap_glFramebufferRenderbuffer},
    {"glFramebufferTexture2D", wrap_glFramebufferTexture2D},
    {"glGenBuffers", wrap_glGenBuffers},
    {"glGenFramebuffers", wrap_glGenFramebuffers},
    {"glGenRenderbuffers", wrap_glGenRenderbuffers},
    {"glGenTextures", wrap_glGenTextures},
    {"glGetBufferParameteriv", wrap_glGetBufferParameteriv},
    {"glGetFloatv", wrap_glGetFloatv},
    {"glGetIntegerv", wrap_glGetIntegerv},
    {"glGetProgramInfoLog", wrap_glGetProgramInfoLog},
    {"glGetProgramiv", wrap_glGetProgramiv},
    {"glGetShaderInfoLog", wrap_glGetShaderInfoLog},
    {"glGetShaderiv", wrap_glGetShaderiv},
    {"glGetString", wrap_glGetString},
    {"glGetUniformLocation", wrap_glGetUniformLocation},
    {"glLinkProgram", wrap_glLinkProgram},
    {"glPixelStorei", wrap_glPixelStorei},
    {"glPolygonOffset", wrap_glPolygonOffset},
    {"glReadPixels", wrap_glReadPixels},
    {"glRenderbufferStorage", wrap_glRenderbufferStorage},
    {"glScissor", wrap_glScissor},
    {"glShaderSource", wrap_glShaderSource},
    {"glStencilFunc", wrap_glStencilFunc},
    {"glStencilMask", wrap_glStencilMask},
    {"glStencilOp", wrap_glStencilOp},
    {"glTexImage2D", wrap_glTexImage2D},
    {"glTexParameterf", wrap_glTexParameterf},
    {"glTexParameteri", wrap_glTexParameteri},
    {"glTexSubImage2D", wrap_glTexSubImage2D},
    {"glUniform1i", wrap_glUniform1i},
    {"glUniform4f", wrap_glUniform4f},
    {"glUniform4fv", wrap_glUniform4fv},
    {"glUseProgram", wrap_glUseProgram},
    {"glValidateProgram", wrap_glValidateProgram},
    {"glVertexAttribPointer", wrap_glVertexAttribPointer},
    {"glViewport", wrap_glViewport},
    {NULL, NULL}
};

svc_handler_fn bridge_gles_lookup(const char *name) {
    for (int i = 0; s_gles_table[i].name != NULL; ++i) {
        if (strcmp(s_gles_table[i].name, name) == 0) {
            return s_gles_table[i].fn;
        }
    }
    return NULL;
}

void bridge_gles_get_frame_stats(uint32_t *draw_arrays, uint32_t *draw_elements, uint32_t *clears, uint32_t *fbo) {
    if (draw_arrays) *draw_arrays = g_draw_arrays_calls;
    if (draw_elements) *draw_elements = g_draw_elements_calls;
    if (clears) *clears = g_clear_calls;
    if (fbo) *fbo = g_bound_fbo;
}

void bridge_gles_reset_frame_stats(void) {
    g_draw_arrays_calls = 0;
    g_draw_elements_calls = 0;
    g_clear_calls = 0;
}

