#ifndef COMMON_BMP_WRITER_H
#define COMMON_BMP_WRITER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Writes a bottom-up RGBA buffer (the row order glReadPixels returns) as a 24-bit BMP. Returns 0 on failure. */
int bmp_write_rgba(const char *filename, int w, int h, const uint8_t *rgba);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_BMP_WRITER_H */
