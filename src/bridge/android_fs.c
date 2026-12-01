#include "android_fs.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

void fill_stat32(void *dst, int64_t size, uint32_t mode) {
    memset(dst, 0, ANDROID_STAT32_SIZE);
    uint32_t size32 = (uint32_t)size;
    uint32_t blksize = 4096;
    uint32_t blocks = (uint32_t)((size + 511) / 512);

    memcpy((uint8_t*)dst + 16, &mode, 4);       /* st_mode */
    memcpy((uint8_t*)dst + 44, &size32, 4);     /* st_size (packed 32-bit offset 44 / 0x2C) */
    memcpy((uint8_t*)dst + 48, &size, 8);       /* st_size (AAPCS 64-bit aligned offset 48 / 0x30) */
    memcpy((uint8_t*)dst + 56, &blksize, 4);    /* st_blksize */
    memcpy((uint8_t*)dst + 60, &blocks, 4);     /* st_blocks */
}

int android_is_font_dir(const char *guest_path) {
    return guest_path && (strcmp(guest_path, ANDROID_FONT_DIR) == 0 || strcmp(guest_path, ANDROID_FONT_DIR "/") == 0);
}

int android_is_font_file(const char *guest_path) {
    return guest_path && strcmp(guest_path, ANDROID_FONT_DIR "/" ANDROID_FONT_NAME) == 0;
}

const char *android_font_host_path(void) {
    static const char *const candidates[] = { "msyh.ttc", "simsun.ttc" };
    static char path[MAX_PATH + 32];
    if (path[0]) return path;

    char windows[MAX_PATH];
    const UINT length = GetWindowsDirectoryA(windows, sizeof(windows));
    if (length == 0 || length >= sizeof(windows)) return NULL;
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
        snprintf(path, sizeof(path), "%s\\Fonts\\%s", windows, candidates[i]);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return path;
    }
    path[0] = '\0';
    return NULL;
}
