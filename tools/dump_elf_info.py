"""Prints the ELF header, segments, dynamic tags and relocation counts of the engine library.

    python tools/dump_elf_info.py [libS3DClient.so]      (default: game/libS3DClient.so)
"""
import struct
import sys
from pathlib import Path

def dump(path):
    with open(path, 'rb') as f:
        data = f.read()

    ehdr = struct.unpack_from('<16sHHIIIIIHHHHHH', data, 0)
    e_phoff = ehdr[5]
    e_phentsize = ehdr[9]
    e_phnum = ehdr[10]

    print("[+] ELF Header:")
    print(f"    Type: {ehdr[1]}, Machine: {ehdr[2]} (ARM={ehdr[2]==40})")
    print(f"    Program headers: {e_phnum} at offset {e_phoff:#x}")

    pt_loads = []
    pt_dynamic = None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align = struct.unpack_from('<IIIIIIII', data, off)
        if p_type == 1: # PT_LOAD
            pt_loads.append((p_offset, p_vaddr, p_filesz, p_memsz, p_flags))
        elif p_type == 2: # PT_DYNAMIC
            pt_dynamic = (p_offset, p_vaddr, p_filesz, p_memsz)

    print(f"[+] PT_LOAD segments: {len(pt_loads)}")
    for s in pt_loads:
        print(f"    vaddr: {s[1]:#010x} memsz: {s[3]:#010x} filesz: {s[2]:#010x} flags: {s[4]:#x}")

    print(f"[+] PT_DYNAMIC: offset={pt_dynamic[0]:#x}, vaddr={pt_dynamic[1]:#x}, size={pt_dynamic[2]:#x}")

    # Parse dynamic
    dyn_off = pt_dynamic[0]
    dyn_sz = pt_dynamic[2]
    tags = {}
    for i in range(dyn_off, dyn_off + dyn_sz, 8):
        tag, val = struct.unpack_from('<ii', data, i)
        if tag == 0: break
        tags[tag] = val

    print("[+] Dynamic Tags:")
    print(f"    DT_STRTAB: {tags.get(5, 0):#x}")
    print(f"    DT_SYMTAB: {tags.get(6, 0):#x}")
    print(f"    DT_REL: {tags.get(17, 0):#x} (size: {tags.get(18, 0)})")
    print(f"    DT_JMPREL: {tags.get(23, 0):#x} (size: {tags.get(2, 0)})")
    print(f"    DT_INIT_ARRAY: {tags.get(25, 0):#x} (size: {tags.get(27, 0)})")

    # Count relocations
    rel_sz = tags.get(18, 0)
    plt_sz = tags.get(2, 0)
    print(f"[+] Relocations: {rel_sz // 8} REL, {plt_sz // 8} PLT REL (Total: {(rel_sz + plt_sz) // 8})")

    # Init array
    init_array_vaddr = tags.get(25, 0)
    init_array_sz = tags.get(27, 0)
    # Find file offset of init array
    init_off = None
    for s in pt_loads:
        if s[1] <= init_array_vaddr < s[1] + s[2]:
            init_off = s[0] + (init_array_vaddr - s[1])
            break
    if init_off:
        init_count = init_array_sz // 4
        inits = struct.unpack_from(f'<{init_count}I', data, init_off)
        print(f"[+] .init_array has {init_count} initializers: {[hex(x) for x in inits[:5]]} ...")

dump(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / 'game' / 'libS3DClient.so')
