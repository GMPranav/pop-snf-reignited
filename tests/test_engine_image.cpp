/*
 * Integration test against the real engine library: test_engine_image <path to libS3DClient.so>
 * Checks the hash, loads it, and verifies every engine and soft-mod patch against its original bytes.
 */
#include "common/sha256.h"
#include "engine/engine_version.h"
#include "host/engine_patches.h"
#include "mods/soft_mod_patches.h"
#include "test_util.h"

#include <stdio.h>
#include <string.h>

bool g_debug_mode = false; /* referenced by engine_patches.cpp */

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("usage: test_engine_image <path to libS3DClient.so>\n");
        return 2;
    }
    char hash[SHA256_HEX_LEN] = "";
    CHECK(sha256_file_hex(argv[1], hash));
    CHECK(strcmp(hash, ENGINE_SO_SHA256) == 0);

    elf32_image_t *img = elf32_image_create(GUEST_MEMORY_SIZE);
    CHECK(img != nullptr);
    if (!img) return test_result();
    elf32_module_t *mod = elf32_load_module(img, argv[1], GUEST_MODULE_BASE);
    CHECK(mod != nullptr);
    if (!mod) return test_result();
    const uint32_t base = mod->base;

    /* The module must fit below the JNI string ring, and the imports into their tables */
    CHECK((uint64_t)base + mod->size <= GUEST_JNI_STRINGS_ADDR);
    CHECK(img->data_import_count <= GUEST_DATA_IMPORT_MAX);
    CHECK(elf32_lookup_symbol(img, "JNI_OnLoad") != 0);
    CHECK(elf32_lookup_symbol(img, "Java_com_ubisoft_pop2_S3DRenderer_engineRunOneFrame") != 0);

    const soft_mods_config_t all = { true, true, true, true };
    const std::vector<GuestPatch> mods = soft_mod_patch_table(all, img, base);
    const std::vector<GuestPatch> engine = engine_patch_table(1920, 1080);
    CHECK(!mods.empty() && !engine.empty());

    /* No two patches may touch the same bytes */
    std::vector<GuestPatch> every = mods;
    every.insert(every.end(), engine.begin(), engine.end());
    for (size_t i = 0; i < every.size(); ++i) {
        for (size_t j = i + 1; j < every.size(); ++j) {
            const uint32_t a = guest_patch_address(img, base, every[i]);
            const uint32_t b = guest_patch_address(img, base, every[j]);
            const bool overlap = a < b + every[j].replacement.size() && b < a + every[i].replacement.size();
            if (overlap) printf("overlap: %s / %s\n", every[i].name, every[j].name);
            CHECK(!overlap);
        }
    }

    std::string error;
    const bool mods_ok = guest_patches_apply(img, base, mods, &error);
    if (!mods_ok) printf("%s\n", error.c_str());
    CHECK(mods_ok);
    const bool engine_ok = engine_apply_patches(img, base, 1920, 1080, &error);
    if (!engine_ok) printf("%s\n", error.c_str());
    CHECK(engine_ok);

    elf32_image_destroy(img);
    return test_result();
}
