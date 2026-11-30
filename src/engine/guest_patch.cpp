#include "guest_patch.h"

#include <stdio.h>
#include <string.h>

std::vector<uint8_t> arm_words(const std::vector<uint32_t> &words) {
    std::vector<uint8_t> bytes(words.size() * 4);
    if (!words.empty()) memcpy(bytes.data(), words.data(), bytes.size());
    return bytes;
}

std::vector<uint8_t> arm_words(std::initializer_list<uint32_t> words) {
    return arm_words(std::vector<uint32_t>(words));
}

std::vector<uint8_t> c_string_bytes(const char *s) {
    return std::vector<uint8_t>(s, s + strlen(s) + 1);
}

static uint32_t encode_branch(uint32_t opcode, uint32_t from_pc, uint32_t to_pc) {
    int32_t displacement = (int32_t)to_pc - (int32_t)(from_pc + 8);
    return opcode | (((uint32_t)displacement >> 2) & 0x00FFFFFFu);
}

uint32_t arm_encode_bl(uint32_t from_pc, uint32_t to_pc) { return encode_branch(0xEB000000u, from_pc, to_pc); }
uint32_t arm_encode_beq(uint32_t from_pc, uint32_t to_pc) { return encode_branch(0x0A000000u, from_pc, to_pc); }

uint32_t guest_patch_address(const elf32_image_t *img, uint32_t module_base, const GuestPatch &patch) {
    uint32_t origin = module_base;
    if (patch.symbol) {
        origin = elf32_lookup_symbol(img, patch.symbol) & ~1u;
        if (!origin) return 0;
    }
    uint64_t address = (uint64_t)origin + patch.offset;
    if (address + patch.expected.size() > img->mem_size) return 0;
    return (uint32_t)address;
}

bool guest_patches_verify(const elf32_image_t *img, uint32_t module_base, const std::vector<GuestPatch> &patches,
                          std::string *error) {
    for (const GuestPatch &patch : patches) {
        char message[256] = "";
        const uint32_t address = guest_patch_address(img, module_base, patch);
        if (patch.expected.empty() || patch.replacement.size() > patch.expected.size()) {
            snprintf(message, sizeof(message), "patch '%s' is malformed", patch.name);
        } else if (!address) {
            snprintf(message, sizeof(message), "patch '%s': site not found (%s+0x%X)", patch.name,
                     patch.symbol ? patch.symbol : "base", patch.offset);
        } else if (memcmp(img->mem + address, patch.expected.data(), patch.expected.size()) != 0) {
            snprintf(message, sizeof(message), "patch '%s': unexpected original bytes at 0x%08X", patch.name, address);
        } else {
            continue;
        }
        if (error) *error = message;
        return false;
    }
    return true;
}

bool guest_patches_apply(elf32_image_t *img, uint32_t module_base, const std::vector<GuestPatch> &patches,
                         std::string *error) {
    if (!guest_patches_verify(img, module_base, patches, error)) return false;
    for (const GuestPatch &patch : patches) {
        if (!patch.replacement.empty()) {
            memcpy(img->mem + guest_patch_address(img, module_base, patch), patch.replacement.data(),
                   patch.replacement.size());
        }
    }
    return true;
}
