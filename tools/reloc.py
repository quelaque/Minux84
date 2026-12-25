#!/usr/bin/env python3
"""Turn a static m68k ELF linked at address 0 with -Wl,-q into a Minux84
relocatable blob:

    image | reloc entries (u16 BE each, padded to 4 bytes) | nrel | imglen | memsize   (u32 BE)

Each reloc entry is an offset into the image divided by 2 (so images are at
most 128K). The loader copies the blob to any address `base`, adds `base` to
the 32-bit word at every offset, and jumps to base+0. memsize includes .bss.
usage: reloc.py in.elf out.m84"""
import struct, sys

R_68K_NONE, R_68K_32, R_68K_PC32, R_68K_PC16, R_68K_PC8 = 0, 1, 4, 5, 6
SHF_ALLOC, SHT_PROGBITS, SHT_RELA, SHN_ABS = 2, 1, 4, 0xFFF1

def convert(path):
    d = open(path, "rb").read()
    assert d[:4] == b"\x7fELF" and d[4] == 1 and d[5] == 2, "not a 32-bit big-endian ELF"
    shoff, = struct.unpack_from(">I", d, 0x20)
    shentsize, shnum, _ = struct.unpack_from(">HHH", d, 0x2E)
    secs = [struct.unpack_from(">10I", d, shoff + i * shentsize) for i in range(shnum)]
    # (name, type, flags, addr, offset, size, link, info, addralign, entsize)
    alloc = [s for s in secs if s[2] & SHF_ALLOC]
    load = [s for s in alloc if s[1] == SHT_PROGBITS and s[5]]
    imglen = (max(s[3] + s[5] for s in load) + 3) & ~3   # reloc table stays aligned
    memsize = max(s[3] + s[5] for s in alloc)
    img = bytearray(imglen)
    for s in load:
        img[s[3]:s[3] + s[5]] = d[s[4]:s[4] + s[5]]
    relocs = []
    for s in secs:
        if s[1] != SHT_RELA or not secs[s[7]][2] & SHF_ALLOC:
            continue
        symtab = secs[s[6]]
        for i in range(s[5] // 12):
            off, info, _ = struct.unpack_from(">IIi", d, s[4] + i * 12)
            typ, sym = info & 0xFF, info >> 8
            if typ in (R_68K_NONE, R_68K_PC32, R_68K_PC16, R_68K_PC8):
                continue
            if typ != R_68K_32:
                sys.exit("%s: unsupported relocation type %d at 0x%x" % (path, typ, off))
            shndx, = struct.unpack_from(">H", d, symtab[4] + sym * 16 + 14)
            if sym and shndx == SHN_ABS:
                continue
            assert off % 2 == 0 and off + 4 <= imglen, "bad reloc offset 0x%x" % off
            relocs.append(off)
    relocs = sorted(set(relocs))
    assert imglen <= 0x20000, "image larger than 128K"
    table = b"".join(struct.pack(">H", r // 2) for r in relocs)
    blob = bytes(img) + table + bytes(-len(table) % 4)
    blob += struct.pack(">III", len(relocs), imglen, memsize)
    return blob, imglen, len(relocs), memsize

if __name__ == "__main__":
    blob, imglen, nrel, mem = convert(sys.argv[1])
    open(sys.argv[2], "wb").write(blob)
    print("%s: image %d bytes, %d relocs, %d bytes in memory" % (sys.argv[2], imglen, nrel, mem))
