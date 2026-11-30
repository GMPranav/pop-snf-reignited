/* Loads a small synthetic ARM shared object and checks mapping, relocations, imports and symbol lookup. */
#include "elf32/elf32_loader.h"
#include "test_util.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static void put32(std::vector<uint8_t> &file, size_t at, uint32_t value) { memcpy(&file[at], &value, 4); }

static std::vector<uint8_t> build_elf(void) {
    std::vector<uint8_t> f(0x900, 0);

    Elf32_Ehdr ehdr;
    memset(&ehdr, 0, sizeof(ehdr));
    memcpy(ehdr.e_ident, "\x7f" "ELF\x01\x01\x01", 7);
    ehdr.e_type = 3;       /* ET_DYN */
    ehdr.e_machine = 40;   /* EM_ARM */
    ehdr.e_phoff = sizeof(ehdr);
    ehdr.e_phentsize = sizeof(Elf32_Phdr);
    ehdr.e_phnum = 2;
    memcpy(&f[0], &ehdr, sizeof(ehdr));

    Elf32_Phdr load;
    memset(&load, 0, sizeof(load));
    load.p_type = PT_LOAD;
    load.p_filesz = (uint32_t)f.size();
    load.p_memsz = (uint32_t)f.size() + 0x100; /* .bss */
    memcpy(&f[sizeof(ehdr)], &load, sizeof(load));

    Elf32_Phdr dynamic;
    memset(&dynamic, 0, sizeof(dynamic));
    dynamic.p_type = PT_DYNAMIC;
    dynamic.p_offset = dynamic.p_vaddr = 0x100;
    dynamic.p_filesz = dynamic.p_memsz = 0x80;
    memcpy(&f[sizeof(ehdr) + sizeof(load)], &dynamic, sizeof(dynamic));

    const uint32_t tags[][2] = {
        { DT_HASH, 0x200 },  { DT_STRTAB, 0x300 },     { DT_SYMTAB, 0x400 },         { DT_REL, 0x500 },
        { DT_RELSZ, 4 * 8 }, { DT_RELENT, 8 },         { DT_INIT_ARRAY, 0x700 },     { DT_INIT_ARRAYSZ, 8 },
        { DT_NULL, 0 },
    };
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); ++i) {
        put32(f, 0x100 + i * 8, tags[i][0]);
        put32(f, 0x100 + i * 8 + 4, tags[i][1]);
    }

    put32(f, 0x200, 1); /* nbucket */
    put32(f, 0x204, 4); /* nchain = number of symbols */

    static const char strings[] = "\0my_func\0puts\0__stack_chk_guard";
    memcpy(&f[0x300], strings, sizeof(strings));

    auto symbol = [&f](int index, uint32_t name, uint32_t value, uint8_t type, uint16_t section) {
        Elf32_Sym s;
        memset(&s, 0, sizeof(s));
        s.st_name = name;
        s.st_value = value;
        s.st_info = (uint8_t)((1 << 4) | type); /* global */
        s.st_shndx = section;
        memcpy(&f[0x400 + index * sizeof(s)], &s, sizeof(s));
    };
    symbol(1, 1, 0x800, STT_FUNC, 1);          /* my_func, defined here */
    symbol(2, 9, 0, STT_FUNC, SHN_UNDEF);      /* puts: imported function */
    symbol(3, 14, 0, STT_OBJECT, SHN_UNDEF);   /* __stack_chk_guard: imported data */

    auto reloc = [&f](int index, uint32_t offset, uint32_t sym, uint32_t type) {
        put32(f, 0x500 + index * 8, offset);
        put32(f, 0x500 + index * 8 + 4, (sym << 8) | type);
    };
    reloc(0, 0x600, 0, R_ARM_RELATIVE);
    reloc(1, 0x604, 2, R_ARM_GLOB_DAT);
    reloc(2, 0x608, 3, R_ARM_ABS32);
    reloc(3, 0x60C, 1, R_ARM_JUMP_SLOT);
    put32(f, 0x600, 0x1234);
    put32(f, 0x608, 4); /* addend */

    put32(f, 0x700, 0x800);
    put32(f, 0x704, 0xFFFFFFFF);
    return f;
}

static uint32_t read32(const elf32_image_t *img, uint32_t address) {
    uint32_t v;
    memcpy(&v, img->mem + address, 4);
    return v;
}

int main(void) {
    const std::vector<uint8_t> file = build_elf();
    FILE *out = fopen("synthetic.so", "wb");
    CHECK(out != nullptr);
    if (!out) return test_result();
    fwrite(file.data(), 1, file.size(), out);
    fclose(out);

    elf32_image_t *img = elf32_image_create(32u * 1024 * 1024);
    CHECK(img != nullptr);
    if (!img) return test_result();

    elf32_module_t *mod = elf32_load_module(img, "synthetic.so", GUEST_MODULE_BASE);
    CHECK(mod != nullptr);
    if (mod) {
        const uint32_t base = mod->base;
        CHECK(base == GUEST_MODULE_BASE);
        CHECK(mod->dynsym_count == 4);
        CHECK(elf32_lookup_symbol(img, "my_func") == base + 0x800);
        CHECK(elf32_lookup_symbol(img, "puts") == 0);
        CHECK(elf32_lookup_symbol(img, "no_such_symbol") == 0);

        /* R_ARM_RELATIVE */
        CHECK(read32(img, base + 0x600) == base + 0x1234);
        /* Imported function: an SVC trampoline followed by BX LR */
        CHECK(read32(img, base + 0x604) == GUEST_TRAMPOLINE_BASE);
        CHECK(img->trampoline_count == 1);
        CHECK(strcmp(img->trampoline_names[0], "puts") == 0);
        CHECK(read32(img, GUEST_TRAMPOLINE_BASE) == 0xEF000000u);
        CHECK(read32(img, GUEST_TRAMPOLINE_BASE + 4) == 0xE12FFF1Eu);
        /* Imported data object: real storage, with the addend applied */
        CHECK(read32(img, base + 0x608) == GUEST_DATA_IMPORT_BASE + 4);
        CHECK(read32(img, GUEST_DATA_IMPORT_BASE) == 0xBAADF00D);
        /* Reference to a symbol of the module itself */
        CHECK(read32(img, base + 0x60C) == base + 0x800);
        /* .init_array */
        CHECK(mod->init_array_count == 2);
        CHECK(mod->init_array[0] == 0x800);
        /* Same name, same trampoline */
        CHECK(elf32_add_trampoline(img, "puts") == GUEST_TRAMPOLINE_BASE);
        CHECK(elf32_add_trampoline(img, "other") == GUEST_TRAMPOLINE_BASE + GUEST_TRAMPOLINE_STRIDE);
    }

    CHECK(elf32_load_module(img, "does_not_exist.so", 0) == nullptr);
    elf32_image_destroy(img);
    return test_result();
}
