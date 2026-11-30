#!/usr/bin/env python3
"""
ShiVa3D STK/SMF Archive Unpacker & Validator
Extracts all assets (models, textures, sounds, scripts) and verifies CRC32 checksums.

    python tools/unpack_stk.py [archive] [output_dir] [--dry-run]

The archive defaults to game/S3DMain.stk (put there by the launcher), the output to ref_assets/extracted_assets
(which is not committed: the extracted assets are copyrighted).
"""

import os
import sys
import struct
import lzma
import zlib
from pathlib import Path

STK_PAK_SIGNATURE = 0x00000008

def compute_crc32(data: bytes, initial_crc: int = 0) -> int:
    return zlib.crc32(data, initial_crc) & 0xFFFFFFFF

def xor_crypt(buffer: bytearray, key: int):
    key_bytes = struct.pack('<I', key)
    for i in range(len(buffer)):
        buffer[i] ^= key_bytes[i & 3]

def decompress_entry(data: bytearray, u_sz: int, comp_method: int) -> bytes:
    if u_sz == 0:
        return b''
    if len(data) == u_sz:
        return bytes(data)
    
    # Method 0x10 is LZMA
    if comp_method == 0x10:
        if len(data) < 5:
            raise ValueError("LZMA data too short for props header")
        props = data[:5]
        lc = props[0] % 9
        lp = (props[0] // 9) % 5
        pb = props[0] // 45
        dict_size = struct.unpack('<I', props[1:5])[0]
        filters = [{'id': lzma.FILTER_LZMA1, 'dict_size': dict_size, 'lc': lc, 'lp': lp, 'pb': pb}]
        return lzma.decompress(data[5:], format=lzma.FORMAT_RAW, filters=filters)
    elif comp_method == 0x00:
        # ZLIB
        return zlib.decompress(data)
    else:
        raise ValueError(f"Unsupported compression method: {comp_method:#x}")

def unpack_stk(stk_path: str, out_dir: str, dry_run: bool = False):
    print(f"[+] Opening: {stk_path}")
    with open(stk_path, 'rb') as f:
        header_data = f.read(25)
        if len(header_data) < 25:
            print("[-] Error: File too small for header")
            return False

        raw_flags_ver, sig, pad, xor_key, num_entries, et_size = struct.unpack('<BI8sIII', header_data)
        version = raw_flags_ver & 0x0F
        comp_method = raw_flags_ver & 0x30

        print(f"    Version: {version}, Compression method flags: {comp_method:#x}")
        print(f"    Signature: {sig:#010x} (Expected: {STK_PAK_SIGNATURE:#010x})")
        print(f"    XOR Key: {xor_key:#010x}")
        print(f"    Entries: {num_entries}")
        print(f"    Entry Table Size: {et_size} bytes")

        if sig != STK_PAK_SIGNATURE:
            print("[-] Error: Invalid signature!")
            return False

        et_data = bytearray(f.read(et_size))
        if len(et_data) != et_size:
            print("[-] Error: Failed to read complete entry table!")
            return False

        xor_crypt(et_data, xor_key)

        # Parse entries
        offset = 0
        entries = []
        for i in range(num_entries):
            fn_len = struct.unpack_from('<I', et_data, offset)[0]
            offset += 4
            fn = et_data[offset:offset+fn_len].decode('utf-8', errors='ignore')
            offset += fn_len
            d_off, c_sz, u_sz, crc, flags = struct.unpack_from('<IIIIH', et_data, offset)
            offset += 18
            entries.append({
                'name': fn,
                'offset': d_off,
                'c_size': c_sz,
                'u_size': u_sz,
                'crc': crc,
                'flags': flags
            })

        print(f"[+] Parsed {len(entries)} file entries.")
        if dry_run:
            print("[+] Dry run mode - validating checksums only...")

        out_base = Path(out_dir)
        ok_count = 0
        err_count = 0

        for idx, entry in enumerate(entries):
            if (idx + 1) % 1000 == 0 or idx + 1 == len(entries):
                print(f"    Processed {idx + 1}/{len(entries)} files...")

            c_sz = entry['c_size']
            u_sz = entry['u_size']

            if c_sz == 0:
                uncomp = b''
            else:
                f.seek(et_size + entry['offset'])
                file_buf = bytearray(f.read(c_sz))
                xor_crypt(file_buf, xor_key)

                # Verify CRC before decompression
                actual_crc = compute_crc32(file_buf)
                if actual_crc != entry['crc']:
                    print(f"[-] CRC mismatch for {entry['name']}: {actual_crc:#x} != {entry['crc']:#x}")
                    err_count += 1
                    continue

                try:
                    uncomp = decompress_entry(file_buf, u_sz, comp_method)
                except Exception as e:
                    print(f"[-] Decompression failed for {entry['name']}: {e}")
                    err_count += 1
                    continue

            if not dry_run:
                target_path = out_base / entry['name']
                target_path.parent.mkdir(parents=True, exist_ok=True)
                with open(target_path, 'wb') as out_f:
                    out_f.write(uncomp)

            ok_count += 1

        print(f"[+] Finished! Successfully processed: {ok_count}/{len(entries)} files. Errors: {err_count}")
        return err_count == 0

if __name__ == '__main__':
    repo = Path(__file__).resolve().parent.parent
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    stk_file = args[0] if args else str(repo / 'game' / 'S3DMain.stk')
    out_folder = args[1] if len(args) > 1 else str(repo / 'ref_assets' / 'extracted_assets')
    ok = unpack_stk(stk_file, out_folder, dry_run='--dry-run' in sys.argv)
    sys.exit(0 if ok else 1)
