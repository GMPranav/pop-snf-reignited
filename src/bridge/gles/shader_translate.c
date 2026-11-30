#include "shader_translate.h"
#include <stdlib.h>
#include <string.h>

char *translate_gles_shader(const char *src, int len) {
    if (!src) return NULL;
    size_t in_len = (len > 0) ? (size_t)len : strlen(src);
    size_t out_cap = in_len + 512;
    char *out = (char*)malloc(out_cap);
    if (!out) return NULL;

    const char *header = 
        "#version 120\n"
        "#define lowp\n"
        "#define mediump\n"
        "#define highp\n";
    strcpy(out, header);
    size_t out_len = strlen(out);

#define APPEND_CHAR(ch) do { \
        if (out_len + 2 >= out_cap) { \
            out_cap = out_cap * 2 + 256; \
            char *new_out = (char*)realloc(out, out_cap); \
            if (!new_out) { free(out); return NULL; } \
            out = new_out; \
        } \
        out[out_len++] = (ch); \
    } while (0)

    const char *p = src;
    const char *end = src + in_len;

    while (p < end) {
        const char *line_start = p;
        while (p < end && (*p == ' ' || *p == '\t')) p++;

        if (p + 9 <= end && strncmp(p, "precision", 9) == 0 && (p + 9 == end || p[9] == ' ' || p[9] == '\t')) {
            APPEND_CHAR('/');
            APPEND_CHAR('/');
            while (p < end && *p != '\n') {
                APPEND_CHAR(*p++);
            }
            if (p < end && *p == '\n') {
                APPEND_CHAR(*p++);
            }
        } else {
            p = line_start;
            while (p < end && *p != '\n') {
                APPEND_CHAR(*p++);
            }
            if (p < end && *p == '\n') {
                APPEND_CHAR(*p++);
            }
        }
    }
#undef APPEND_CHAR
    out[out_len] = '\0';
    return out;
}
