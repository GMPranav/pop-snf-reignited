#include "etc1_decode.h"
#include <stdlib.h>

/* Standard ETC1 block decompressor (converts 4x4 ETC1 compressed block to 24-bit RGB) */
static const int s_etc1_modifiers[8][4] = {
    { 2,   8,  -2,   -8 },
    { 5,  17,  -5,  -17 },
    { 9,  29,  -9,  -29 },
    { 13,  42, -13,  -42 },
    { 18,  60, -18,  -60 },
    { 24,  80, -24,  -80 },
    { 33, 106, -33, -106 },
    { 47, 183, -47, -183 }
};

static inline uint8_t etc1_clamp(int val) {
    if (val < 0) return 0;
    if (val > 255) return 255;
    return (uint8_t)val;
}

static inline uint8_t convert4To8(int b) {
    b &= 0xF;
    return (uint8_t)((b << 4) | b);
}

static inline uint8_t convert5To8(int b) {
    b &= 0x1F;
    return (uint8_t)((b << 3) | (b >> 2));
}

static inline uint8_t convertDiff(int base, int diff) {
    diff &= 7;
    if (diff & 4) diff -= 8;
    return convert5To8(base + diff);
}

static void etc1_decode_subblock(uint8_t *dst_rgb, int stride_rgb, int r, int g, int b,
                                 const int *table, uint32_t low, int second, int flipped,
                                 int max_w, int max_h) {
    int baseX = (second && !flipped) ? 2 : 0;
    int baseY = (second && flipped) ? 2 : 0;

    for (int i = 0; i < 8; ++i) {
        int x, y;
        if (flipped) {
            x = baseX + (i >> 1);
            y = baseY + (i & 1);
        } else {
            x = baseX + (i >> 2);
            y = baseY + (i & 3);
        }
        if (x >= max_w || y >= max_h) continue;

        int k = y + (x * 4);
        int offset = ((low >> k) & 1) | ((low >> (k + 15)) & 2);
        int delta = table[offset];

        uint8_t *q = dst_rgb + y * stride_rgb + x * 3;
        q[0] = etc1_clamp(r + delta);
        q[1] = etc1_clamp(g + delta);
        q[2] = etc1_clamp(b + delta);
    }
}

static void etc1_decode_block(const uint8_t *src, uint8_t *dst_rgb, int stride_rgb, int max_w, int max_h) {
    uint32_t high = ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) | ((uint32_t)src[2] << 8) | src[3];
    uint32_t low  = ((uint32_t)src[4] << 24) | ((uint32_t)src[5] << 16) | ((uint32_t)src[6] << 8) | src[7];

    int r1, r2, g1, g2, b1, b2;
    if (high & 2) {
        int rBase = (high >> 27) & 0x1F;
        int gBase = (high >> 19) & 0x1F;
        int bBase = (high >> 11) & 0x1F;
        r1 = convert5To8(rBase);
        r2 = convertDiff(rBase, high >> 24);
        g1 = convert5To8(gBase);
        g2 = convertDiff(gBase, high >> 16);
        b1 = convert5To8(bBase);
        b2 = convertDiff(bBase, high >> 8);
    } else {
        r1 = convert4To8(high >> 28);
        r2 = convert4To8(high >> 24);
        g1 = convert4To8(high >> 20);
        g2 = convert4To8(high >> 16);
        b1 = convert4To8(high >> 12);
        b2 = convert4To8(high >> 8);
    }

    int tableIndexA = 7 & (high >> 5);
    int tableIndexB = 7 & (high >> 2);
    const int *tableA = s_etc1_modifiers[tableIndexA];
    const int *tableB = s_etc1_modifiers[tableIndexB];
    int flipped = (high & 1) != 0;

    etc1_decode_subblock(dst_rgb, stride_rgb, r1, g1, b1, tableA, low, 0, flipped, max_w, max_h);
    etc1_decode_subblock(dst_rgb, stride_rgb, r2, g2, b2, tableB, low, 1, flipped, max_w, max_h);
}

uint8_t *etc1_decode_image(const uint8_t *src, int width, int height) {
    if (width <= 0 || height <= 0) return NULL;
    uint8_t *dst = (uint8_t*)calloc(1, width * height * 3);
    if (!dst) return NULL;
    int stride = width * 3;
    const uint8_t *block_ptr = src;
    for (int by = 0; by < height; by += 4) {
        int max_h = (height - by < 4) ? (height - by) : 4;
        for (int bx = 0; bx < width; bx += 4) {
            int max_w = (width - bx < 4) ? (width - bx) : 4;
            etc1_decode_block(block_ptr, dst + by * stride + bx * 3, stride, max_w, max_h);
            block_ptr += 8;
        }
    }
    return dst;
}
