#include "startup_splash.h"
#include "log.h"

#include <stdio.h>
#include <GL/gl.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

/* The Android activity displays app_splash.png while ShiVa3D initializes.
 * Present the same image from the native host until the guest engine is
 * ready to submit its first frame. */
void show_startup_splash(SDL_Window *window) {
    int image_w = 0, image_h = 0, components = 0;
    unsigned char *pixels = stbi_load("app_splash.png", &image_w, &image_h,
                                     &components, 4);
    if (!pixels) {
        fprintf(stderr, "[!] Startup splash unavailable (app_splash.png): %s\n",
                stbi_failure_reason());
        return;
    }

    int drawable_w = 0, drawable_h = 0;
    SDL_GL_GetDrawableSize(window, &drawable_w, &drawable_h);
    if (drawable_w <= 0 || drawable_h <= 0 || image_w <= 0 || image_h <= 0) {
        stbi_image_free(pixels);
        return;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image_w, image_h, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);

    const float image_aspect = (float)image_w / (float)image_h;
    const float drawable_aspect = (float)drawable_w / (float)drawable_h;
    float half_w = 1.0f;
    float half_h = 1.0f;
    if (drawable_aspect > image_aspect) {
        half_w = image_aspect / drawable_aspect;
    } else {
        half_h = drawable_aspect / image_aspect;
    }

    glViewport(0, 0, drawable_w, drawable_h);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_TRIANGLE_STRIP);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(-half_w, -half_h);
        glTexCoord2f(1.0f, 1.0f); glVertex2f( half_w, -half_h);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(-half_w,  half_h);
        glTexCoord2f(1.0f, 0.0f); glVertex2f( half_w,  half_h);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDeleteTextures(1, &texture);
    SDL_GL_SwapWindow(window);
    if (g_debug_mode) {
        printf("[+] Displaying Ubisoft startup splash while the engine loads.\n");
    }
}
