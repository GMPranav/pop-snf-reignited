#ifndef BRIDGE_ANDROID_FS_H
#define BRIDGE_ANDROID_FS_H
/* The parts of Android's file system the engine relies on: the layout of struct stat, and the system font folder,
 * which Windows has no equivalent of. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* sizeof(struct stat) on 32-bit Android. The engine keeps it on its stack, right below its saved registers, so not
 * one byte more may be written. */
#define ANDROID_STAT32_SIZE 104

/* Fills a guest struct stat */
void fill_stat32(void *dst, int64_t size, uint32_t mode);

/* The system font the engine draws Chinese text with */
#define ANDROID_FONT_DIR  "/system/fonts"
#define ANDROID_FONT_NAME "DroidSansFallback.ttf"

int android_is_font_dir(const char *guest_path);
int android_is_font_file(const char *guest_path);

/* The Windows font that stands in for it (Microsoft YaHei, else SimSun), or NULL if neither is installed */
const char *android_font_host_path(void);

#ifdef __cplusplus
}
#endif

#endif /* BRIDGE_ANDROID_FS_H */
