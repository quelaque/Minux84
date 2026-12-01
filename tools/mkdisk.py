#!/usr/bin/env python3
"""Build a 400K Linux84 floppy: raw .dsk + DiskCopy 4.2 .image.
usage: mkdisk.py boot.bin kernel.bin out_basename [app.bin ...]
Layout: 0 boot blocks (1K) | 1K kernel (<63K) | 64K app directory | apps"""
import os, sys, struct
boot, kern, out, apps = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
APPDIR = 65536
bb = bytearray(open(boot, "rb").read()); k = open(kern, "rb").read()
assert len(bb) <= 1024, "boot block too big"
ksz = (len(k) + 511) & ~511
assert 1024 + ksz <= APPDIR, "kernel too big"
i = bb.find(b"\xDE\xAD\xBE\xEF"); assert i > 0
bb[i:i+4] = struct.pack(">I", ksz)
img = bytearray(409600)
img[0:len(bb)] = bb
img[1024:1024+len(k)] = k
d = bytearray(512); d[0:8] = b"L84APPS\0"; struct.pack_into(">H", d, 8, len(apps))
pos = APPDIR + 512
assert len(apps) <= 20, "max 20 apps"
for n, a in enumerate(apps):
    data = open(a, "rb").read()
    assert len(data) <= 0x4000, a + " larger than 16K"
    name = os.path.splitext(os.path.basename(a))[0].lower()[:15].encode()
    struct.pack_into(">16sII", d, 16 + n * 24, name, pos, len(data))
    assert pos + len(data) <= 409600, "floppy full"
    img[pos:pos+len(data)] = data
    pos += (len(data) + 511) & ~511
img[APPDIR:APPDIR+512] = d
img = bytes(img)
open(out + ".dsk", "wb").write(img)
s = 0
for j in range(0, len(img), 2):
    s = (s + ((img[j] << 8) | img[j+1])) & 0xFFFFFFFF
    s = ((s >> 1) | (s << 31)) & 0xFFFFFFFF
name = b"Linux84"
hdr = bytes([len(name)]) + name + bytes(63 - len(name))
hdr += struct.pack(">IIIIBBH", len(img), 0, s, 0, 0, 0x02, 0x0100)
open(out + ".image", "wb").write(hdr + img)
print("kernel %d bytes, %d app(s), used %d of 409600 bytes -> %s.dsk / %s.image" % (len(k), len(apps), pos, out, out))
