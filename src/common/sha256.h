#ifndef COMMON_SHA256_H
#define COMMON_SHA256_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHA256_HEX_LEN 65 /* 64 hex digits + NUL */

/* Lower-case hex SHA-256 of a buffer (Windows CNG). Returns 0 on failure. */
int sha256_hex(const void *data, size_t size, char out[SHA256_HEX_LEN]);

/* Same for a whole file. Returns 0 if it cannot be read. */
int sha256_file_hex(const char *path, char out[SHA256_HEX_LEN]);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_SHA256_H */
