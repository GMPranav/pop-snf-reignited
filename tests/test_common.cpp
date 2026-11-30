/* Shared helpers: SHA-256, the BMP writer, the language table and the GPU preference registry string. */
#include "common/bmp_writer.h"
#include "common/languages.h"
#include "common/sha256.h"
#include "common/win32_display_tweaks.h"
#include "test_util.h"

#include <stdio.h>
#include <string.h>

int main(void) {
    char hash[SHA256_HEX_LEN];
    CHECK(sha256_hex("abc", 3, hash));
    CHECK(strcmp(hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    FILE *f = fopen("abc.bin", "wb");
    CHECK(f != nullptr);
    if (f) {
        fputs("abc", f);
        fclose(f);
        char file_hash[SHA256_HEX_LEN];
        CHECK(sha256_file_hex("abc.bin", file_hash) && strcmp(file_hash, hash) == 0);
        remove("abc.bin");
    }
    CHECK(!sha256_file_hex("no_such_file", hash));

    /* 3x1 image: rows are padded to 4 bytes and stored as BGR */
    const uint8_t rgba[12] = { 1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255 };
    CHECK(bmp_write_rgba("small.bmp", 3, 1, rgba));
    uint8_t file[128] = { 0 };
    f = fopen("small.bmp", "rb");
    CHECK(f != nullptr);
    if (f) {
        const size_t size = fread(file, 1, sizeof(file), f);
        fclose(f);
        CHECK(size == 54 + 12);
        CHECK(file[0] == 'B' && file[1] == 'M' && file[2] == 66);
        CHECK(file[18] == 3 && file[22] == 1 && file[28] == 24);
        CHECK(file[54] == 3 && file[55] == 2 && file[56] == 1 && file[62] == 7 && file[63] == 0);
        remove("small.bmp");
    }
    CHECK(!bmp_write_rgba("bad.bmp", 0, 1, rgba));

    CHECK(g_supported_language_count == 12);
    CHECK(language_index("EN") == 0);
    CHECK(g_supported_languages[language_index("es")].engine_id == 4);
    CHECK(g_supported_languages[language_index("fr")].engine_id == 1);
    CHECK(language_index("xx") == -1 && language_index(nullptr) == -1);

    CHECK(merge_gpu_preference_value("", 2) == "GpuPreference=2;SwapEffectUpgradeEnable=0;");
    CHECK(merge_gpu_preference_value("", 0) == "SwapEffectUpgradeEnable=0;");
    CHECK(merge_gpu_preference_value("GpuPreference=1;SwapEffectUpgradeEnable=1;", 0) == "SwapEffectUpgradeEnable=0;");
    const std::string kept = merge_gpu_preference_value("AutoHDREnable=1;GpuPreference=1;", 2);
    CHECK(kept == "GpuPreference=2;SwapEffectUpgradeEnable=0;AutoHDREnable=1;");
    CHECK(merge_gpu_preference_value(kept, 2) == kept); /* stable, so nothing is rewritten */

    return test_result();
}
