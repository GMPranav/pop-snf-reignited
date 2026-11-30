"""Lists the imported and exported symbols of the engine library, grouped by kind.

    python tools/dump_symbols.py [libS3DClient.so]      (default: game/libS3DClient.so)
"""
import struct
import sys
from pathlib import Path

SO_PATH = sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / 'game' / 'libS3DClient.so'

with open(SO_PATH, 'rb') as f:
    elf = f.read()

e_type, e_machine, e_version, e_entry, e_phoff, e_shoff, e_flags, e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHIIIIIHHHHHH', elf, 16)
shstr_offset = e_shoff + e_shstrndx * e_shentsize
sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, sh_link, sh_info, sh_addralign, sh_entsize = struct.unpack_from('<IIIIIIIIII', elf, shstr_offset)
shstrtab = elf[sh_offset:sh_offset+sh_size]

sections = {}
for i in range(e_shnum):
    sec_off = e_shoff + i * e_shentsize
    s_name_idx, s_type, s_flags, s_addr, s_offset, s_size, s_link, s_info, s_addralign, s_entsize = struct.unpack_from('<IIIIIIIIII', elf, sec_off)
    name_end = shstrtab.find(b'\x00', s_name_idx)
    s_name = shstrtab[s_name_idx:name_end].decode()
    sections[s_name] = (s_type, s_addr, s_offset, s_size, s_link, s_info, s_entsize)

s_type, s_addr, s_offset, s_size, s_link, s_info, s_entsize = sections['.dynsym']
dynstr_sec = sections['.dynstr']
dynstr = elf[dynstr_sec[2]:dynstr_sec[2]+dynstr_sec[3]]

undef = []
defined = []
for off in range(s_offset, s_offset+s_size, s_entsize):
    st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from('<IIIBBH', elf, off)
    if st_name != 0:
        name_end = dynstr.find(b'\x00', st_name)
        sym_name = dynstr[st_name:name_end].decode()
        if st_shndx == 0:
            undef.append((sym_name, st_info & 0xf))
        else:
            defined.append((sym_name, st_value, st_size, st_info & 0xf))

print(f"Total undefined: {len(undef)}")
print(f"Total defined exports: {len(defined)}")

# Categorize undefined
gles = [s for s, t in undef if s.startswith('gl')]
al = [s for s, t in undef if s.startswith('al')]
pthread = [s for s, t in undef if 'pthread' in s]
math = [s for s, t in undef if any(m in s for m in ['sin', 'cos', 'tan', 'sqrt', 'pow', 'atan', 'ceil', 'floor', 'fabs', 'fmod', 'log', 'exp'])]
mem_str = [s for s, t in undef if any(m in s for m in ['mem', 'str', 'alloc', 'free', 'printf', 'scanf', 'puts', 'io', 'file', 'open', 'read', 'write', 'seek', 'close'])]
misc = [s for s, t in undef if s not in gles and s not in al and s not in pthread and s not in math and s not in mem_str]

print(f"\nGLES symbols ({len(gles)}):", sorted(gles))
print(f"\nOpenAL symbols ({len(al)}):", sorted(al))
print(f"\npthread symbols ({len(pthread)}):", sorted(pthread))
print(f"\nMath symbols ({len(math)}):", sorted(math))
print(f"\nMisc symbols ({len(misc)}):", sorted(misc))
