#ifndef GLES_INTERNAL_H
#define GLES_INTERNAL_H
/* State shared between the GLES bridge modules. */

#include <stdint.h>
#include "gles_procs.h"
#include "../bridge_gles.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_RENDERBUFFER_BINDING 0x8CA7
#define GL_FRAMEBUFFER_ 0x8D40
#define GL_READ_FRAMEBUFFER_ 0x8CA8
#define GL_DRAW_FRAMEBUFFER_ 0x8CA9

/* Offscreen (optionally multisampled) default framebuffer, see offscreen_fbo.c */
typedef struct {
    int      active;
    int      samples;
    int      w, h;
    GLuint   main_fbo, main_color_rb, main_depth_rb;   /* what the guest renders into */
    GLuint   resolve_fbo, resolve_color_rb;            /* single-sample copy used for scaling/readback */
} gles_offscreen_t;

typedef struct {
    int   enabled;
    int   render_w, render_h;
    int   dst_x, dst_y, dst_w, dst_h;
    float scale_x, scale_y;
} gles_scaling_t;

extern gles_offscreen_t g_off;
extern gles_scaling_t g_scaling;
extern uint32_t g_bound_fbo;        /* framebuffer the guest believes is bound */
extern int s_gles_debug_mode;

GLuint off_display_fbo(void);       /* framebuffer that holds the finished (single-sample) image */
void off_resolve(void);             /* resolves the multisampled frame; leaves the guest framebuffer bound */

#ifdef __cplusplus
}
#endif

#endif /* GLES_INTERNAL_H */
