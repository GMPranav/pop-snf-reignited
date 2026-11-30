/* Declarative guest patches: nothing is written unless every site holds the expected bytes. */
#include "engine/guest_patch.h"
#include "test_util.h"

#include <string.h>

static uint32_t read32(const elf32_image_t *img, uint32_t address) {
    uint32_t v;
    memcpy(&v, img->mem + address, 4);
    return v;
}
static void write32(elf32_image_t *img, uint32_t address, uint32_t v) { memcpy(img->mem + address, &v, 4); }

int main(void) {
    elf32_image_t *img = elf32_image_create(32u * 1024 * 1024);
    CHECK(img != nullptr);
    if (!img) return test_result();
    const uint32_t base = GUEST_MODULE_BASE;
    write32(img, base + 0x100, 0x11111111);
    write32(img, base + 0x200, 0x22222222);

    std::vector<GuestPatch> patches = {
        { "first", nullptr, 0x100, arm_words({ 0x11111111 }), arm_words({ 0xAAAAAAAA }) },
        { "second", nullptr, 0x200, arm_words({ 0x99999999 }), arm_words({ 0xBBBBBBBB }) },
    };
    std::string error;
    CHECK(!guest_patches_apply(img, base, patches, &error));
    CHECK(error.find("second") != std::string::npos);
    CHECK(read32(img, base + 0x100) == 0x11111111); /* the valid patch was not applied either */

    patches[1].expected = arm_words({ 0x22222222 });
    CHECK(guest_patches_apply(img, base, patches, &error));
    CHECK(read32(img, base + 0x100) == 0xAAAAAAAA);
    CHECK(read32(img, base + 0x200) == 0xBBBBBBBB);
    CHECK(!guest_patches_apply(img, base, patches, &error)); /* the originals are gone */

    /* Missing symbol, out of range, replacement longer than the verified bytes */
    CHECK(!guest_patches_verify(img, base, { { "sym", "missing", 0, arm_words({ 0 }), {} } }, &error));
    CHECK(!guest_patches_verify(img, base, { { "far", nullptr, 0x7FFFFFF0, arm_words({ 0 }), {} } }, &error));
    CHECK(!guest_patches_verify(img, base, { { "long", nullptr, 0x300, arm_words({ 0 }), arm_words({ 1, 2 }) } }, &error));

    /* A shorter replacement of a string leaves the tail alone */
    memcpy(img->mem + base + 0x400, "Coins:Sword", 12);
    CHECK(guest_patches_apply(img, base, { { "str", nullptr, 0x400, c_string_bytes("Coins:Sword"), c_string_bytes("Sword") } },
                              &error));
    CHECK(strcmp((const char*)img->mem + base + 0x400, "Sword") == 0);

    /* Branch encodings (offset is relative to the instruction + 8) */
    CHECK(arm_encode_bl(0x1000, 0x1008) == 0xEB000000u);
    CHECK(arm_encode_bl(0x1008, 0x1000) == 0xEBFFFFFCu);
    CHECK(arm_encode_beq(0x2000, 0x2010) == 0x0A000002u);
    CHECK(arm_encode_bl(0x007A5C5C, 0x007A33F4) == 0xEBFFF5E4u); /* as used by the particle patch */

    elf32_image_destroy(img);
    return test_result();
}
