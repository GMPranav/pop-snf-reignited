#pragma once
/*
 * Access to a ShiVa3D HUDTree in guest memory:
 *   +0x10: TagEntry *tags      (each entry: uint32_t unk, const char *name)
 *   +0x14: uint32_t element_count
 *   +0x1C: HUDElement **elements
 * HUDElement +0x04 holds the flags (bit 0 visible, bit 1 active / clickable), +0x0C its vertical position.
 */
#include <stdint.h>
#include <string.h>
#include "elf32/elf32_loader.h"

struct HudTree {
    uint32_t address = 0;
    uint32_t count = 0;
    uint32_t tags = 0;
    uint32_t elements = 0;

    bool operator!=(const HudTree &o) const {
        return address != o.address || count != o.count || tags != o.tags || elements != o.elements;
    }
};

static constexpr uint32_t HUD_FLAG_VISIBLE = 1u;
static constexpr uint32_t HUD_FLAG_ACTIVE = 2u;

static inline uint32_t guest_u32(const elf32_image_t *img, uint32_t address) {
    uint32_t value = 0;
    if (address && (uint64_t)address + 4 <= img->mem_size) memcpy(&value, img->mem + address, 4);
    return value;
}

/* False if there is no usable tree at the address */
static inline bool hud_tree_read(const elf32_image_t *img, uint32_t address, HudTree &tree) {
    if (!img || !img->mem || !address) return false;
    tree.address = address;
    tree.count = guest_u32(img, address + 0x14);
    tree.tags = guest_u32(img, address + 0x10);
    tree.elements = guest_u32(img, address + 0x1c);
    return tree.tags && tree.elements && tree.count != 0 && tree.count <= 2000;
}

/* Calls visit(tag, element_address) for every tagged element until it returns false. element_address is only
 * passed on if at least element_size bytes of it lie inside guest memory (0 otherwise). */
template <typename Visit>
static inline void hud_tree_for_each(const elf32_image_t *img, const HudTree &tree, Visit visit) {
    for (uint32_t i = 0; i < tree.count; ++i) {
        const uint32_t tag = guest_u32(img, tree.tags + i * 8 + 4);
        if (!tag || tag >= img->mem_size) continue;
        const uint32_t element = guest_u32(img, tree.elements + i * 4);
        if (!visit((const char*)(img->mem + tag), element)) return;
    }
}

static inline bool hud_element_valid(const elf32_image_t *img, uint32_t element, uint32_t size = 8) {
    return element && (uint64_t)element + size < img->mem_size;
}

static inline bool tag_contains_any(const char *tag, const char *const *patterns, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (strstr(tag, patterns[i])) return true;
    }
    return false;
}
template <size_t N>
static inline bool tag_contains_any(const char *tag, const char *const (&patterns)[N]) {
    return tag_contains_any(tag, patterns, N);
}

/* A bounded list of elements found in a tree, re-collected when the tree changes */
template <uint32_t Capacity>
struct HudElementList {
    uint32_t elements[Capacity];
    uint32_t count = 0;

    bool full() const { return count >= Capacity; }
    void clear() { count = 0; }
    void add(const elf32_image_t *img, uint32_t element) {
        if (!full() && hud_element_valid(img, element)) elements[count++] = element;
    }
    /* Clears flag bits on every collected element */
    void clear_flags(elf32_image_t *img, uint32_t bits) const {
        for (uint32_t i = 0; i < count; ++i) {
            if (!hud_element_valid(img, elements[i])) continue;
            uint32_t flags = guest_u32(img, elements[i] + 4) & ~bits;
            memcpy(img->mem + elements[i] + 4, &flags, 4);
        }
    }
};
