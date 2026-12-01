/* Guest struct stat bounds and the stand-in for Android's system font. */
#include "bridge/android_fs.h"
#include "test_util.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* Nothing may be written past the guest structure: the engine's saved registers sit behind it */
    uint8_t buffer[ANDROID_STAT32_SIZE + 32];
    memset(buffer, 0xCD, sizeof(buffer));
    fill_stat32(buffer, 123456, 0100666);
    for (size_t i = ANDROID_STAT32_SIZE; i < sizeof(buffer); ++i) CHECK(buffer[i] == 0xCD);

    uint32_t mode = 0;
    int64_t size = 0;
    memcpy(&mode, buffer + 16, sizeof(mode));
    memcpy(&size, buffer + 48, sizeof(size));
    CHECK(mode == 0100666);
    CHECK(size == 123456);

    CHECK(android_is_font_dir("/system/fonts"));
    CHECK(android_is_font_dir("/system/fonts/"));
    CHECK(!android_is_font_dir("/system/fonts2"));
    CHECK(!android_is_font_dir(nullptr));
    CHECK(android_is_font_file("/system/fonts/DroidSansFallback.ttf"));
    CHECK(!android_is_font_file("/system/fonts/Other.ttf"));
    CHECK(!android_is_font_file("DroidSansFallback.ttf"));
    CHECK(!android_is_font_file(nullptr));

    /* Windows editions without both fonts exist, so only a returned path is required to open */
    const char *font = android_font_host_path();
    if (font) {
        FILE *f = fopen(font, "rb");
        CHECK(f != nullptr);
        if (f) fclose(f);
    }
    return test_result();
}
