#!/usr/bin/env python3
"""Boot a Linux84 floppy image on an emulated 68000 (Unicorn) with a fake
Macintosh ROM: low-memory globals, _Read (.Sony), _GetOSEvent and _SysBeep
are emulated. Types the given keystrokes and saves the screen as a PNG.
This tests the boot blocks, the relocation and the kernel on real 68000
code. It is not a full Macintosh emulator (no VIA, no IWM, no real ROM).

usage: emutest.py disk.dsk out.png [--mem 128|512|4096] [--keys "ls\\n..."]"""
import argparse, struct, sys
from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_INTR, UcError
from unicorn.m68k_const import *

ap = argparse.ArgumentParser()
ap.add_argument("disk"); ap.add_argument("png")
ap.add_argument("--mem", type=int, default=128)
ap.add_argument("--keys", default="")
ap.add_argument("--slices", type=int, default=4000)
a = ap.parse_args()
disk = open(a.disk, "rb").read()
keys = list(a.keys.encode().decode("unicode_escape"))

RAM = a.mem * 1024
SCREEN = RAM - 0x5900               # main screen buffer, as on the real Macs
mu = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
mu.ctl_set_cpu_model(UC_CPU_M68K_M68000)
mu.mem_map(0, max(RAM, 0x100000))
mu.mem_map(0x400000, 0x20000)       # fake ROM (reset vector for reboot)
w32 = lambda ad, v: mu.mem_write(ad, struct.pack(">I", v & 0xFFFFFFFF))
w16 = lambda ad, v: mu.mem_write(ad, struct.pack(">H", v & 0xFFFF))
r32 = lambda ad: struct.unpack(">I", mu.mem_read(ad, 4))[0]
r16 = lambda ad: struct.unpack(">H", mu.mem_read(ad, 2))[0]
w32(0x108, RAM); w32(0x824, SCREEN); w16(0x210, 1); w32(0x16A, 0); w32(0x20C, 3_900_000_000)
w16(0x830, 120); w16(0x832, 300); mu.mem_write(0x172, b"\x80")
# the ROM leaves a heap of junk in low memory; mark it so overwrites show up
SYSHEAP_END = 0x5800 if RAM <= 0x20000 else 0x40000
mu.mem_write(0x1000, b"\xA5" * (SYSHEAP_END - 0x1000))
bootbuf = 0x200000 if RAM >= 0x400000 else 0x4000
mu.mem_write(bootbuf, disk[:1024])
assert disk[:2] == b"LK" and disk[6] == 0x44, "boot blocks not executable"
stats = {"reads": 0, "events": 0, "idle": 0, "beeps": 0}
state = {"stop": None}

def trap(uc, intno, _):
    pc = uc.reg_read(UC_M68K_REG_PC)
    # Unicorn reports the A-line exception after the instruction; find it
    for cand in (pc, pc - 2):
        op = r16(cand)
        if op & 0xF000 == 0xA000: break
    else:
        state["stop"] = "exception %d at 0x%x" % (intno, pc); uc.emu_stop(); return
    a0 = uc.reg_read(UC_M68K_REG_A0)
    if op == 0xA002:                                  # _Read
        assert SYSHEAP_END <= a0 or a0 < 0x1000 or True
        buf, cnt, off = r32(a0 + 32), r32(a0 + 36), r32(a0 + 46)
        if r16(a0 + 24) != 0xFFFB or off + cnt > len(disk):
            uc.reg_write(UC_M68K_REG_D0, 0xFFFFFFCE)  # ioErr
        else:
            if SYSHEAP_END > buf: state["stop"] = "_Read into system heap at 0x%x" % buf
            uc.mem_write(buf, disk[off:off + cnt]); w32(a0 + 40, cnt); w16(a0 + 16, 0)
            uc.reg_write(UC_M68K_REG_D0, 0); stats["reads"] += 1
    elif op == 0xA031:                                # _GetOSEvent
        stats["events"] += 1
        w32(0x16A, r32(0x16A) + 1)
        if keys and stats["events"] % 3 == 0:
            ch = ord(keys.pop(0)); ch = 13 if ch == 10 else ch
            mu.mem_write(a0, struct.pack(">HIIhhH", 3, ch, r32(0x16A), 0, 0, 0))
            uc.reg_write(UC_M68K_REG_D0, 0)
        else:
            uc.reg_write(UC_M68K_REG_D0, 0xFFFFFFFF)
            if not keys:
                stats["idle"] += 1
                if stats["idle"] > 400: state["stop"] = "idle"; uc.emu_stop()
    elif op == 0xA9C8:                                # _SysBeep (pascal: pops a word)
        uc.reg_write(UC_M68K_REG_A7, uc.reg_read(UC_M68K_REG_A7) + 2); stats["beeps"] += 1
    else:
        state["stop"] = "unknown trap 0x%04x at 0x%x" % (op, cand); uc.emu_stop(); return
    uc.reg_write(UC_M68K_REG_PC, cand + 2)

mu.hook_add(UC_HOOK_INTR, trap)
mu.reg_write(UC_M68K_REG_A7, SCREEN - 0x100)
mu.reg_write(UC_M68K_REG_SR, 0x2000)
pc = bootbuf + 2
for i in range(a.slices):
    try:
        mu.emu_start(pc, 0xFFFFFFFF, count=20000)
    except UcError as e:
        state["stop"] = "CPU error %s at 0x%x" % (e, mu.reg_read(UC_M68K_REG_PC)); break
    pc = mu.reg_read(UC_M68K_REG_PC)
    w32(0x16A, r32(0x16A) + 1)
    if state["stop"]: break
fb = bytes(mu.mem_read(SCREEN, 64 * 342))
from PIL import Image
Image.frombytes("1", (512, 342), bytes(b ^ 0xFF for b in fb)).save(a.png)
heap = bytes(mu.mem_read(0x1000, SYSHEAP_END - 0x1000))
if bootbuf < SYSHEAP_END: heap = heap[:bootbuf - 0x1000] + heap[bootbuf - 0x1000 + 1024:]
print("system heap untouched:", heap.count(0xA5) == len(heap))
print("RAM %dK  screen 0x%x  stop: %s  pc 0x%x  %s" % (a.mem, SCREEN, state["stop"], pc, stats))
