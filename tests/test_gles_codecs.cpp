/* The software ETC1 decoder and the GLSL ES -> GLSL 1.20 translator. */
#include "bridge/gles/etc1_decode.h"
#include "bridge/gles/shader_translate.h"
#include "test_util.h"

#include <stdlib.h>
#include <string.h>

static bool pixel_is(const uint8_t *rgb, int width, int x, int y, int r, int g, int b) {
    const uint8_t *p = rgb + (y * width + x) * 3;
    return p[0] == r && p[1] == g && p[2] == b;
}

static void test_etc1(void) {
    /* Individual mode, both halves black, modifier table 0, pixel index 0 (= +2) */
    const uint8_t black[8] = { 0 };
    uint8_t *img = etc1_decode_image(black, 4, 4);
    CHECK(img != nullptr);
    if (img) {
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) CHECK(pixel_is(img, 4, x, y, 2, 2, 2));
        }
        free(img);
    }

    /* Left half red = 15 (255), right half 0; not flipped. Second block: black. Checks block placement too. */
    uint8_t two[16] = { 0 };
    two[0] = 0xF0;
    img = etc1_decode_image(two, 8, 4);
    CHECK(img != nullptr);
    if (img) {
        CHECK(pixel_is(img, 8, 0, 0, 255, 2, 2));
        CHECK(pixel_is(img, 8, 1, 3, 255, 2, 2));
        CHECK(pixel_is(img, 8, 2, 0, 2, 2, 2));
        CHECK(pixel_is(img, 8, 4, 0, 2, 2, 2));
        free(img);
    }

    /* Differential mode: base red 31 (255), difference -4 for the second half (27 -> 222); flipped (top/bottom) */
    const uint8_t diff[8] = { (31 << 3) | 4, 0, 0, 2 /* diff */ | 1 /* flip */, 0, 0, 0, 0 };
    img = etc1_decode_image(diff, 4, 4);
    CHECK(img != nullptr);
    if (img) {
        CHECK(pixel_is(img, 4, 0, 0, 255, 2, 2));
        CHECK(pixel_is(img, 4, 3, 3, 224, 2, 2));
        free(img);
    }

    /* Sizes that are not multiples of four are clipped, not overrun */
    img = etc1_decode_image(black, 2, 1);
    CHECK(img != nullptr);
    if (img) {
        CHECK(pixel_is(img, 2, 1, 0, 2, 2, 2));
        free(img);
    }
    CHECK(etc1_decode_image(black, 0, 4) == nullptr);
}

static void test_shader(void) {
    const char *source = "precision mediump float;\n  precision highp int;\nuniform float precisionScale;\nvoid main() {}\n";
    char *out = translate_gles_shader(source, 0);
    CHECK(out != nullptr);
    if (out) {
        CHECK(strncmp(out, "#version 120\n#define lowp\n#define mediump\n#define highp\n", 56) == 0);
        CHECK(strstr(out, "//precision mediump float;") != nullptr);
        CHECK(strstr(out, "//precision highp int;") != nullptr);
        CHECK(strstr(out, "\nuniform float precisionScale;\n") != nullptr);
        CHECK(strstr(out, "void main() {}") != nullptr);
        free(out);
    }
    /* An explicit length cuts the source */
    out = translate_gles_shader("abc\nxyz\n", 4);
    CHECK(out && strstr(out, "abc") && !strstr(out, "xyz"));
    free(out);
    CHECK(translate_gles_shader(nullptr, 0) == nullptr);
}

int main(void) {
    test_etc1();
    test_shader();
    return test_result();
}
