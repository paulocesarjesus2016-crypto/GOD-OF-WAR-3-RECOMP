#!/usr/bin/env python3
"""PPU module hash used by RPCS3 patch.yml (PPUModule.cpp ppu_hash).

SHA-1 over every program header (p_type/p_flags u32 BE, then for PT_LOAD
with p_memsz != 0: p_vaddr/p_memsz u64 BE and the p_filesz segment bytes).

usage: ppu_hash.py <EBOOT.elf>
Prints the 40-char lowercase hex hash on stdout.
"""
import hashlib
import struct
import sys


def ppu_hash(path):
    with open(path, "rb") as f:
        d = f.read()
    if len(d) < 0x40 or d[0:4] != b"\x7fELF" or d[4] != 2 or d[5] != 2:
        raise ValueError("not an ELF64 big-endian file")
    e_phoff = struct.unpack_from(">Q", d, 0x20)[0]
    e_phentsize = struct.unpack_from(">H", d, 0x36)[0]
    e_phnum = struct.unpack_from(">H", d, 0x38)[0]
    if e_phentsize < 56 or e_phoff + e_phnum * e_phentsize > len(d):
        raise ValueError("bad program header table")
    sha = hashlib.sha1()
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        (p_type, p_flags, p_offset, p_vaddr, p_paddr,
         p_filesz, p_memsz, p_align) = struct.unpack_from(">IIQQQQQQ", d, off)
        sha.update(struct.pack(">I", p_type))
        sha.update(struct.pack(">I", p_flags))
        if p_type == 1 and p_memsz:
            if p_offset + p_filesz > len(d):
                raise ValueError("PT_LOAD outside file")
            sha.update(struct.pack(">Q", p_vaddr))
            sha.update(struct.pack(">Q", p_memsz))
            sha.update(d[p_offset:p_offset + p_filesz])
    return sha.hexdigest()


def main():
    if len(sys.argv) != 2:
        sys.stderr.write("usage: ppu_hash.py <EBOOT.elf>\n")
        return 2
    try:
        print(ppu_hash(sys.argv[1]))
    except OSError as e:
        sys.stderr.write("ppu_hash: %s\n" % e)
        return 1
    except ValueError as e:
        sys.stderr.write("ppu_hash: %s\n" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
