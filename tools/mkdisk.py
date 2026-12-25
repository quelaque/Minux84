#!/usr/bin/env python3
"""Build a bootable 400K Minux84 floppy: raw .dsk + DiskCopy 4.2 .image.

usage: mkdisk.py [--root DIR] [--version V] boot.bin kernel.m84 out_basename [app.m84 ...]

--root DIR puts the files under DIR on the disk (the user's files: they live
in the data area, see below); "@VERSION@" in them becomes --version.

The disk is a valid MFS volume (readable by every 68000 Mac ROM) named
"Minux84" holding one invisible file, "Minux84 System", whose data fork is
the payload. The ROM mounts the volume, then runs our boot blocks, which read
the kernel straight from the payload's disk offset.

  block 0-1   boot blocks          block 2-3  MFS volume info + block map
  block 4-15  MFS file directory   block 16+  allocation blocks (1K each)
  payload (at 0x2000): kernel blob | pad to 64K | app section (0x12000):
  app directory (offsets relative to it) | apps | the files' data area.
  The boot loader reads the kernel, the app directory and the data area; the
  kernel reads an app when it is run, and writes the data area back when the
  user saves (both through the ROM's floppy driver)."""
import os, struct, sys, time

DISK = 409600
AL_START, AL_SIZE, AL_BLOCKS = 16, 1024, 391
DIR_START, DIR_LEN = 4, 12
PAYLOAD = AL_START * 512                    # 0x2000
APPDIR = PAYLOAD + 0x10000                  # 0x12000
APP_MAX = 0x4000

def blob_info(b):
    nrel, imglen, mem = struct.unpack(">III", b[-12:])
    return b[:-12], imglen, nrel, mem

def patch(buf, tag, value):
    i = buf.find(tag); assert i >= 0, tag
    buf[i:i+4] = struct.pack(">I", value)

# The data area (src/kernel.c, "file system"): a 16-byte header, 48 nodes of
# 28 bytes, then the pool with the files' bytes back to back.
NN, NODE = 48, 28
K_FILE, K_DIR = 0, 1

def data_area(size, root, version):
    nodes = [(0, "/", 0, K_DIR, b"")]                 # (mtime, name, parent, kind, data)
    now = (int(time.time()) + 2082844800) & 0xFFFFFFFF
    index = {"": 0}
    def add(path, kind, data=b""):
        parent = index[os.path.dirname(path)]
        nodes.append((now, os.path.basename(path), parent, kind, data))
        index[path] = len(nodes) - 1
    if root:
        for d, dirs, files in sorted(os.walk(root)):
            rel = os.path.relpath(d, root); rel = "" if rel == "." else rel
            dirs.sort()
            for n in dirs: add(os.path.join(rel, n), K_DIR)
            for n in sorted(files):
                data = open(os.path.join(d, n), "rb").read().replace(b"@VERSION@", version.encode())
                add(os.path.join(rel, n), K_FILE, data)
    for n in ("apps", "tmp", ".trash"):
        if n not in index: add(n, K_DIR)
    assert len(nodes) <= NN, "too many files for the data area"
    area = bytearray(size); pool = bytearray()
    for i, (mtime, name, parent, kind, data) in enumerate(nodes):
        assert len(name.encode()) < 16, "file name too long: " + name
        off = len(pool) if data else 0
        struct.pack_into(">I16shBBHH", area, 16 + i * NODE, mtime, name.encode(), parent, 1, kind, len(data), off)
        pool += data
    assert 16 + NN * NODE + len(pool) <= size, "the files do not fit in the data area"
    area[16 + NN * NODE:16 + NN * NODE + len(pool)] = pool
    area[0:6] = b"M84FS\x01"; struct.pack_into(">H", area, 6, len(pool))
    return bytes(area)

def main():
    args = sys.argv[1:]; root = None; version = "?"
    while args and args[0].startswith("--"):
        if args[0] == "--root": root = args[1]
        elif args[0] == "--version": version = args[1]
        args = args[2:]
    boot, kern, out, apps = args[0], args[1], args[2], args[3:]
    bb = bytearray(open(boot, "rb").read())
    assert len(bb) <= 1024, "boot block too big"
    k, klen, krel, kmem = blob_info(open(kern, "rb").read())
    k = bytearray(k)
    readlen = (len(k) + 511) & ~511
    kmem = (max(kmem, readlen) + 255) & ~255
    assert PAYLOAD + len(k) <= APPDIR, "kernel too big"

    # payload: kernel, app directory, apps
    pay = bytearray(APPDIR - PAYLOAD)
    pay[:len(k)] = k
    d = bytearray(512); d[0:8] = b"M84APPS\0"; struct.pack_into(">H", d, 8, len(apps))
    assert len(apps) <= 20, "max 20 apps"
    data = bytearray()
    pos = APPDIR + 512
    for n, a in enumerate(apps):
        b = open(a, "rb").read()
        _, _, _, mem = blob_info(b)
        assert len(b) <= APP_MAX and mem <= APP_MAX, a + " is larger than 16K"
        name = os.path.splitext(os.path.basename(a))[0].lower()[:15].encode()
        struct.pack_into(">16sII", d, 16 + n * 24, name, pos - APPDIR, len(b))  # relative to the section
        b += bytes(-len(b) % 512)
        data += b; pos += len(b)
    pay += d + data
    alen = 512                                  # the loader reads the directory only
    # the files' data area: as big as the kernel asks (base+12), empty at first
    # (the kernel finds no valid header and makes the default files)
    dsize, = struct.unpack(">I", bytes(k[12:16]))
    assert dsize % 512 == 0 and 0 < dsize <= 0x8000, "bad data area size"
    doff = APPDIR + 512 + len(data)
    k[8:12] = struct.pack(">I", doff)          # tell the kernel where things are
    k[16:20] = struct.pack(">I", APPDIR)
    pay[:len(k)] = k
    pay += data_area(dsize, root, version)
    for tag, v in ((b"KOFF", PAYLOAD), (b"KLEN", klen), (b"KREL", krel), (b"KMEM", kmem),
                   (b"AOFF", APPDIR), (b"ALEN", alen), (b"DOFF", doff), (b"DLEN", dsize)):
        patch(bb, tag, v)
    nblk = (len(pay) + AL_SIZE - 1) // AL_SIZE
    assert nblk <= AL_BLOCKS, "floppy full"

    img = bytearray(DISK)
    img[0:len(bb)] = bb
    img[PAYLOAD:PAYLOAD+len(pay)] = pay

    # MFS master directory block (block 2) + 12-bit allocation map
    now = (int(time.time()) + 2082844800) & 0xFFFFFFFF
    mdb = bytearray(1024)
    vn = b"Minux84"
    struct.pack_into(">HIIHHHHHIIHIH", mdb, 0, 0xD2D7, now, 0, 0, 1, DIR_START, DIR_LEN,
                     AL_BLOCKS, AL_SIZE, 8192, AL_START, 17, AL_BLOCKS - nblk)
    mdb[36] = len(vn); mdb[37:37+len(vn)] = vn
    for i in range(nblk):                    # file uses allocation blocks 2..nblk+1
        val = 1 if i == nblk - 1 else i + 3
        bit = i * 12; byte = 64 + bit // 8
        if bit % 8 == 0:
            mdb[byte] = val >> 4; mdb[byte+1] = (mdb[byte+1] & 0x0F) | ((val & 0xF) << 4)
        else:
            mdb[byte] = (mdb[byte] & 0xF0) | (val >> 8); mdb[byte+1] = val & 0xFF
    img[1024:2048] = mdb

    # file directory entry
    name = b"Minux84 System"
    fe = bytearray(51 + len(name)); fe += bytes(len(fe) % 2)
    finfo = b"m84k" + b"M84!" + struct.pack(">HIH", 0x4000, 0, 0)  # invisible
    struct.pack_into(">BB16sIHIIHIIII", fe, 0, 0x80, 0, finfo, 16, 2,
                     len(pay), nblk * AL_SIZE, 0, 0, 0, now, now)
    fe[50] = len(name); fe[51:51+len(name)] = name
    img[DIR_START*512:DIR_START*512+len(fe)] = fe

    img = bytes(img)
    open(out + ".dsk", "wb").write(img)
    s = 0
    for j in range(0, len(img), 2):
        s = (s + ((img[j] << 8) | img[j+1])) & 0xFFFFFFFF
        s = ((s >> 1) | (s << 31)) & 0xFFFFFFFF
    hdr = bytes([len(vn)]) + vn + bytes(63 - len(vn))
    hdr += struct.pack(">IIIIBBH", len(img), 0, s, 0, 0, 0x02, 0x0100)
    open(out + ".image", "wb").write(hdr + img)
    print("kernel %d+%d relocs (%d bytes in RAM), %d app(s), payload %d KB -> %s.dsk / %s.image"
          % (klen, krel, kmem, len(apps), nblk, out, out))

main()
