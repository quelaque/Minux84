#!/usr/bin/env python3
# Build a 400K Macintosh floppy: raw .dsk + DiskCopy 4.2 image.
import sys, struct
boot, kern, out = sys.argv[1], sys.argv[2], sys.argv[3]
bb = bytearray(open(boot, "rb").read()); k = open(kern, "rb").read()
assert len(bb) <= 1024, "boot block too big"
ksz = (len(k) + 511) & ~511
i = bb.find(b"\xDE\xAD\xBE\xEF"); assert i > 0
bb[i:i+4] = struct.pack(">I", ksz)
bb += bytes(1024 - len(bb))
img = bytes(bb) + k + bytes(ksz - len(k))
assert len(img) <= 409600, "kernel too big for 400K floppy"
img += bytes(409600 - len(img))
open(out + ".dsk", "wb").write(img)
s = 0
for j in range(0, len(img), 2):
    s = (s + ((img[j] << 8) | img[j+1])) & 0xFFFFFFFF
    s = ((s >> 1) | (s << 31)) & 0xFFFFFFFF
name = b"Linux84"
hdr = bytes([len(name)]) + name + bytes(63 - len(name))
hdr += struct.pack(">IIIIBBH", len(img), 0, s, 0, 0, 0x02, 0x0100)
open(out + ".image", "wb").write(hdr + img)
print("kernel %d bytes, floppy images: %s.dsk %s.image" % (len(k), out, out))
