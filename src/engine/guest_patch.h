#pragma once
/*
 * Declarative binary patches of the guest engine. Every patch states the bytes it expects to overwrite; a set is
 * applied only after all of its sites have been verified, so an unexpected binary is never half patched.
 */
#include <initializer_list>
#include <stdint.h>
#include <string>
#include <vector>
#include "elf32/elf32_loader.h"

struct GuestPatch {
    const char *name;
    const char *symbol;             /* exported symbol the site is relative to, or nullptr for the module base */
    uint32_t offset;                /* from the symbol (or from the module base) */
    std::vector<uint8_t> expected;  /* original bytes at the site */
    std::vector<uint8_t> replacement; /* at most as long as expected */
};

/* ARM instruction words (little endian) as patch bytes */
std::vector<uint8_t> arm_words(std::initializer_list<uint32_t> words);
std::vector<uint8_t> arm_words(const std::vector<uint32_t> &words);
/* A NUL terminated string as patch bytes */
std::vector<uint8_t> c_string_bytes(const char *s);

/* ARM branch encodings from the instruction at from_pc to to_pc */
uint32_t arm_encode_bl(uint32_t from_pc, uint32_t to_pc);
uint32_t arm_encode_beq(uint32_t from_pc, uint32_t to_pc);

/* Guest address of a patch site, or 0 if its symbol is missing or it lies outside guest memory */
uint32_t guest_patch_address(const elf32_image_t *img, uint32_t module_base, const GuestPatch &patch);

/* Checks every site holds the expected bytes. On failure describes the first mismatch in *error. */
bool guest_patches_verify(const elf32_image_t *img, uint32_t module_base, const std::vector<GuestPatch> &patches,
                          std::string *error);

/* Verifies the whole set, then writes it. Nothing is written if verification fails. */
bool guest_patches_apply(elf32_image_t *img, uint32_t module_base, const std::vector<GuestPatch> &patches,
                         std::string *error);
