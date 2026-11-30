#ifndef ETC1_DECODE_H
#define ETC1_DECODE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Decodes an ETC1 image into tightly packed RGB8. Returns a malloc()ed buffer (caller frees) or NULL. */
uint8_t *etc1_decode_image(const uint8_t *src, int width, int height);

#ifdef __cplusplus
}
#endif

#endif /* ETC1_DECODE_H */
