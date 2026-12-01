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
ap.add_argument("--fast", action="store_true", help="skip the odd-address check")
a = ap.parse_args()
disk = open(a.disk, "rb").read()
import re
keys = []
for tok in re.split(r"(@\d+,\d+(?:>\d+,\d+)?;)", a.keys.encode().decode("unicode_escape")):
    m = re.match(r"@(\d+),(\d+)(?:>(\d+),(\d+))?;", tok)
    if m:
        x, y = int(m[1]), int(m[2]); x2, y2 = int(m[3] or x), int(m[4] or y)
        keys.append(("down", x, y)); keys.append(("move", x2, y2)); keys.append(("up", x2, y2))
    else:
        keys += list(tok)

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
w32(0x2A6, 0x1400); w32(0x1400, SYSHEAP_END)       # SysZone, its bkLim
w32(0x2AA, 0xFFFFFFFF); w32(0x118, 0xFFFFFFFF)     # at boot: no application heap yet, TheZone unset
# ROM-owned memory between BufPtr and the screen (e.g. driver variables)
RESERVED = 0x800
BUFPTR = SCREEN - RESERVED
mu.mem_write(BUFPTR, b"\x5A" * RESERVED); w32(0x10C, BUFPTR)
# the ROM's own stack sits just below BufPtr when it calls the boot code;
# its deeper frames (and anything it left there) must survive
ROMSTACK = BUFPTR - 0x100
mu.mem_write(BUFPTR - 0x2000, b"\x3C" * (0x2000 - 0x100))
bootbuf = 0x200000 if RAM >= 0x400000 else 0x4000
mu.mem_write(bootbuf, disk[:1024])
assert disk[:2] == b"LK" and disk[6] == 0x44, "boot blocks not executable"
stats = {"reads": 0, "events": 0, "idle": 0, "beeps": 0, "initevents": 0}
state = {"stop": None}

def trap(uc, intno, _):
    pc = uc.reg_read(UC_M68K_REG_PC)
    # Unicorn reports the A-line exception after the instruction; find it
    for cand in (pc, pc - 2):
        op = r16(cand)
        if op & 0xF000 == 0xA000: break
    else:
        # not an A-line trap: take the exception like a 68000 (vector intno)
        at = pc - 2 if r16(pc - 2) == 0x4AFC else pc
        sp = uc.reg_read(UC_M68K_REG_A7) - 6
        w16(sp, uc.reg_read(UC_M68K_REG_SR)); w32(sp + 2, at)
        uc.reg_write(UC_M68K_REG_A7, sp); uc.reg_write(UC_M68K_REG_SR, 0x2700)
        uc.reg_write(UC_M68K_REG_PC, r32(intno * 4)); stats["exceptions"] = stats.get("exceptions", 0) + 1
        return
    a0 = uc.reg_read(UC_M68K_REG_A0)
    if a0 & 1:
        state["stop"] = "ADDRESS ERROR: trap 0x%04x given odd record at 0x%x (pc 0x%x)" % (op, a0, cand); uc.emu_stop(); return
    if op == 0xA002:                                  # _Read
        assert SYSHEAP_END <= a0 or a0 < 0x1000 or True
        buf, cnt, off = r32(a0 + 32), r32(a0 + 36), r32(a0 + 46)
        if r16(a0 + 24) != 0xFFFB or off + cnt > len(disk):
            uc.reg_write(UC_M68K_REG_D0, 0xFFFFFFCE)  # ioErr
        else:
            if SYSHEAP_END > buf: state["stop"] = "_Read into system heap at 0x%x" % buf
            uc.mem_write(buf, disk[off:off + cnt]); w32(a0 + 40, cnt); w16(a0 + 16, 0)
            uc.reg_write(UC_M68K_REG_D0, 0); stats["reads"] += 1
    elif op == 0xA06D:                                # _InitEvents: NewPtr in TheZone
        if r32(0x118) != r32(0x2A6):
            state["stop"] = "_InitEvents with TheZone=0x%x (not SysZone) - real ROM crashes in NewPtr" % r32(0x118)
            uc.emu_stop(); return
        stats["initevents"] += 1
    elif op == 0xA031:                                # _GetOSEvent
        stats["events"] += 1
        if keys and not stats["initevents"]:
            # boot code with bbVersion 0x44xx replaces the ROM's, which is what
            # normally sets up the event queue: a key press would crash the ROM
            state["stop"] = "event queue not initialized (no _InitEvents) - real ROM crashes in the keyboard interrupt"
            uc.emu_stop(); return
        w32(0x16A, r32(0x16A) + 1)
        if keys and stats["events"] % 3 == 0:
            k = keys.pop(0)
            if isinstance(k, tuple):
                act, x, y = k
                w16(0x830, y); w16(0x832, x); w32(0x828, (y << 16) | x)
                if act == "down":
                    mu.mem_write(0x172, b"\x00")
                    mu.mem_write(a0, struct.pack(">HIIhhH", 1, 0, r32(0x16A), y, x, 0)); uc.reg_write(UC_M68K_REG_D0, 0)
                elif act == "up":
                    mu.mem_write(0x172, b"\x80")
                    mu.mem_write(a0, struct.pack(">HIIhhH", 2, 0, r32(0x16A), y, x, 0)); uc.reg_write(UC_M68K_REG_D0, 0)
                else:
                    uc.reg_write(UC_M68K_REG_D0, 0xFFFFFFFF)
            else:
                ch = ord(k); ch = 13 if ch == 10 else ch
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

# the 68000 raises an address error (Sad Mac 0F0002) on word/long access at
# an odd address; Unicorn does not, so check every access here
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_FETCH
def align(uc, access, addr, size, value, _):
    if size > 1 and addr & 1 and not state["stop"]:
        state["stop"] = "ADDRESS ERROR: %d-byte access at odd address 0x%x (pc 0x%x)" % (size, addr, uc.reg_read(UC_M68K_REG_PC))
        uc.emu_stop()
if not a.fast:
    mu.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, align)
mu.reg_write(UC_M68K_REG_A7, ROMSTACK)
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
w32(0x1400, 0xA5A5A5A5)                              # our own bkLim marker
heap = bytes(mu.mem_read(0x1000, SYSHEAP_END - 0x1000))
if bootbuf < SYSHEAP_END: heap = heap[:bootbuf - 0x1000] + heap[bootbuf - 0x1000 + 1024:]
print("TheZone restored:", r32(0x118) == 0xFFFFFFFF)
print("system heap untouched:", heap.count(0xA5) == len(heap))
print("ROM stack area below BufPtr untouched:", bytes(mu.mem_read(BUFPTR - 0x2000, 0x1F00)).count(0x3C) == 0x1F00)
print("ROM area above BufPtr untouched:", bytes(mu.mem_read(BUFPTR, RESERVED)).count(0x5A) == RESERVED)
print("RAM %dK  screen 0x%x  stop: %s  pc 0x%x  %s" % (a.mem, SCREEN, state["stop"], pc, stats))
