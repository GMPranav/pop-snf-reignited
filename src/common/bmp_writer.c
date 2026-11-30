#include "bmp_writer.h"

#include <stdio.h>
#include <stdlib.h>

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

int bmp_write_rgba(const char *filename, int w, int h, const uint8_t *rgba) {
    if (!filename || !rgba || w <= 0 || h <= 0) return 0;

    const int row_stride = (w * 3 + 3) & ~3; /* rows are padded to 4 bytes */
    const uint32_t image_size = (uint32_t)row_stride * (uint32_t)h;

    uint8_t header[54] = { 'B', 'M' };
    put32(header + 2, 54 + image_size);
    put32(header + 10, 54);  /* pixel data offset */
    put32(header + 14, 40);  /* BITMAPINFOHEADER */
    put32(header + 18, (uint32_t)w);
    put32(header + 22, (uint32_t)h);
    header[26] = 1;          /* planes */
    header[28] = 24;         /* bits per pixel */
    put32(header + 34, image_size);

    uint8_t *row = (uint8_t *)calloc(1, (size_t)row_stride);
    if (!row) return 0;

    int ok = 0;
    FILE *f = fopen(filename, "wb");
    if (f) {
        ok = fwrite(header, 1, sizeof(header), f) == sizeof(header);
        for (int y = 0; ok && y < h; ++y) {
            const uint8_t *src = rgba + (size_t)y * (size_t)w * 4;
            for (int x = 0; x < w; ++x) {
                row[x * 3 + 0] = src[x * 4 + 2]; /* B */
                row[x * 3 + 1] = src[x * 4 + 1]; /* G */
                row[x * 3 + 2] = src[x * 4 + 0]; /* R */
            }
            ok = fwrite(row, 1, (size_t)row_stride, f) == (size_t)row_stride;
        }
        fclose(f);
    }
    free(row);
    return ok;
}
