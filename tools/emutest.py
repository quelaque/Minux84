#!/usr/bin/env python3
"""Boot a Minux84 floppy image on an emulated 68000 (Unicorn) and save the
screen as a PNG.

What is modelled:
  * the ROM only as far as Minux84 uses it: the low-memory globals at boot,
    _Read and _Write (the .Sony driver), and its level-1 interrupt handler
    while the CPU accepts interrupts: Ticks and Time, the floppy driver's
    motor timer, and the two things that would crash a real Mac here: posting
    an event (there is no event queue unless SysEvtMask is 0) and drawing the
    ROM's pointer over our screen (unless CrsrBusy is set). A disk call with
    interrupts off would hang on a real Mac and is an error, as is any other
    A-line trap, and a disk call while the driver believes the motor is on
    but someone switched it off behind its back.
  * the hardware the kernel drives itself: the 6522 VIA (IFR/IER rules, the
    shift register modes, VBL and one-second flags, port B), an M0110 keyboard
    on the shift register, a quadrature mouse on the SCC DCD inputs and VIA
    port B, and the IWM (motor lines, Q6/Q7, the status register).
  * 68000 alignment: a word or long access at an odd address is an error
    (Sad Mac 0F0002 on a real machine).

It is not a full Macintosh emulator; use it to catch our own mistakes before
trying Mini vMac, MAME or real hardware.

usage: emutest.py disk.dsk out.png [--mem 128|512|4096] [--keys "ls\\n..."]
                  [--save-disk after.dsk]
  keys: text to type; "\\n" is Return. "@x,y>x2,y2;" moves the mouse to x,y,
  presses the button, drags to x2,y2 and releases; ending in "^" instead of
  ";" keeps the button down (to capture an open menu); "@x,y." just moves.
  "\u2318x" types x with the Command key held; "\u21e7@x,y;" clicks with Shift
  held; "~" waits about a second.
  --modem CMD joins a program to the modem port (see tools/m84proxy.py)."""
import argparse, re, struct, sys
from unicorn import (Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_INTR, UcError,
                     UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE)
from unicorn.m68k_const import *

ap = argparse.ArgumentParser()
ap.add_argument("disk"); ap.add_argument("png")
ap.add_argument("--mem", type=int, default=128)
ap.add_argument("--keys", default="")
ap.add_argument("--slices", type=int, default=6000)
ap.add_argument("--fast", action="store_true", help="skip the odd-address check")
ap.add_argument("--elf", default="build/kernel.elf", help="kernel ELF, to check the kernel's own mouse position")
ap.add_argument("--wait", type=int, default=300,
                help="slices (about 1/60 s each) after start before typing: the start-up screen")
ap.add_argument("--settle", type=int, default=300, help="slices to run after the last input before the screenshot")
ap.add_argument("--dump", default="", help="kernel symbols to print at the end, e.g. nwz,wz:8")
ap.add_argument("--trace", default="", help="kernel functions to log with their first stack arguments, e.g. menu_action,click")
ap.add_argument("--modem", default="", help="a command joined to the modem port (SCC channel A) at 19200 baud, e.g. the web helper with --stdio")
ap.add_argument("--save-disk", default="", help="write the floppy, with what the kernel saved, to this file")
ap.add_argument("--motor-timeout", type=int, default=90, help="ticks before the ROM's driver switches the floppy off")
ap.add_argument("--absmouse", action="store_true",
                help="move the mouse like Mini vMac / Infinite Mac: write MTemp/RawMouse, no quadrature")
a = ap.parse_args()
disk = bytearray(open(a.disk, "rb").read())

# ---- input script ---------------------------------------------------------
KMAP = "asdfhgzxc\0vbqweryt123465=97-80]ou[ip\rlj'k;\\,/nm.\t `\b"
KMAPS = "ASDFHGZXC\0VBQWERYT!@#$^%+(&_*)}OU{IP\rLJ\"K:|<?NM>\t ~\b"
script = []; shift_click = False
for tok in re.split(r"(@\d+,\d+(?:>\d+,\d+)?[;^.])", a.keys.encode("latin-1", "backslashreplace").decode("unicode_escape")):
    m = re.match(r"@(\d+),(\d+)(?:>(\d+),(\d+))?([;^.])", tok)
    if m and m[5] == ".":                                   # "@x,y." only moves the mouse
        script.append(("goto", int(m[1]), int(m[2]))); continue
    if m:
        x, y = int(m[1]), int(m[2]); x2, y2 = int(m[3] or x), int(m[4] or y)
        script += [("goto", x, y), ("button", 1), ("goto", x2, y2)]
        if m[5] == ";": script.append(("button", 0))      # "^": keep holding (for a screenshot)
        if shift_click: script.append(("key", 0x38 << 1 | 0x81)); shift_click = False
        continue
    cmd = False
    for ch in tok:
        if ch == "~": script.append(("pause", 60)); continue   # "~": wait about a second
        if ch == "\u2318": cmd = True; continue          # "⌘x": x with the Command key held
        if ch == "\u21e7":                               # "⇧@x,y;": a click with Shift held
            script.append(("key", 0x38 << 1 | 1)); shift_click = True; continue
        ch = "\r" if ch == "\n" else ch
        if cmd:
            code = KMAP.index(ch.lower())
            script += [("key", 0x37 << 1 | 1), ("key", code << 1 | 1), ("key", code << 1 | 0x81), ("key", 0x37 << 1 | 0x81)]
            cmd = False; continue
        if ch in KMAP:
            code = KMAP.index(ch); script += [("key", code << 1 | 1), ("key", code << 1 | 0x81)]
        elif ch in KMAPS:
            code = KMAPS.index(ch)
            script += [("key", 0x38 << 1 | 1), ("key", code << 1 | 1), ("key", code << 1 | 0x81), ("key", 0x38 << 1 | 0x81)]
        else:
            sys.exit("can't type %r" % ch)


def elf_symbols(path):
    d = open(path, "rb").read()
    shoff, = struct.unpack_from(">I", d, 0x20); shentsize, shnum, _ = struct.unpack_from(">HHH", d, 0x2E)
    secs = [struct.unpack_from(">10I", d, shoff + i * shentsize) for i in range(shnum)]
    syms = {}
    for sh in secs:
        if sh[1] != 2: continue                           # SHT_SYMTAB
        strtab = secs[sh[6]]
        for i in range(sh[5] // 16):
            name, value = struct.unpack_from(">II", d, sh[4] + i * 16)
            n = d[strtab[4] + name:d.index(b"\0", strtab[4] + name)].decode()
            syms[n] = value
    return syms

# ---- machine --------------------------------------------------------------
RAM = a.mem * 1024
SCREEN = RAM - 0x5900
mu = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
mu.ctl_set_cpu_model(UC_CPU_M68K_M68000)
mu.mem_map(0, max(RAM, 0x100000))
mu.mem_map(0x400000, 0x20000)                      # ROM (reset vector for reboot)
w32 = lambda ad, v: mu.mem_write(ad, struct.pack(">I", v & 0xFFFFFFFF))
w16 = lambda ad, v: mu.mem_write(ad, struct.pack(">H", v & 0xFFFF))
r32 = lambda ad: struct.unpack(">I", mu.mem_read(ad, 4))[0]
r16 = lambda ad: struct.unpack(">H", mu.mem_read(ad, 2))[0]
w32(0x108, RAM); w32(0x824, SCREEN); w16(0x210, 1); w32(0x16A, 0); w32(0x20C, 3_900_000_000)
w16(0x144, 0xFFEF); mu.mem_write(0x8CD, b"\0")       # SysEvtMask as the ROM leaves it; CrsrBusy
for ad in (0x828, 0x82C, 0x830): w16(ad, 171); w16(ad + 2, 256)   # MTemp, RawMouse, Mouse (v, h)
SYSHEAP_END = 0x5800 if RAM <= 0x20000 else 0x40000
mu.mem_write(0x1000, b"\xA5" * (SYSHEAP_END - 0x1000))   # ROM's system heap: must survive
w32(0x2A6, 0x1400); w32(0x1400, SYSHEAP_END)        # SysZone, its bkLim
w32(0x2AA, 0xFFFFFFFF); w32(0x118, 0xFFFFFFFF)      # no application heap at boot
RESERVED = 0x800                                     # ROM-owned memory above BufPtr
BUFPTR = SCREEN - RESERVED
mu.mem_write(BUFPTR, b"\x5A" * RESERVED); w32(0x10C, BUFPTR)
ROMSTACK = BUFPTR - 0x100                            # the ROM's stack when it calls us
mu.mem_write(BUFPTR - 0x200, b"\x3C" * (0x200 - 0x100))   # its frame that calls our boot code
bootbuf = 0x200000 if RAM >= 0x400000 else 0x4000
mu.mem_write(bootbuf, bytes(disk[:1024]))
assert disk[:2] == b"LK" and disk[6] == 0x44, "boot blocks not executable"

st = {"stop": None, "reads": 0, "writes": 0, "slice": 0, "takeover": False,
      "kbd_cmds": 0, "exceptions": 0, "idle_from": None, "rom_irqs": 0}
# the ROM's floppy driver has just read the boot blocks: motor on
rom = {"drv_motor": True, "idle": 0, "btn": 0}
iwm = {"lines": 1 << 8, "mode": 0x17}  # bit n&~1: the line set by IWM register n|1 (bit 8: motor on)

# ---- VIA + keyboard ---------------------------------------------------------
via = {"ifr": 0, "ier": 0x7F, "acr": 0, "sr": 0, "kbd_reply": None, "kbd_due": None, "shift_in": False,
       "pa": 0x7B, "snd_on": False}                 # port A: main screen and sound pages, volume 3
# ---- sound: the buffer at the top of memory, one word a scan line -------------
# The high bytes are samples; the low bytes drive the 400K drive's motor speed
# (128K and 512K), so they must never change. While port B bit 7 is 0 the
# sound plays: each frame's 370 samples are measured (transitions -> Hz).
SNDBUF = RAM - 0x300
sound = {"frames": 0, "hz": {}, "pwm_ok": True, "page_ok": True}
mu.mem_write(SNDBUF, bytes([0x80, 0x5A] * 370))

mouse = {"x": 256, "y": 171, "x1": 0, "x2": 0, "y1": 0, "y2": 0, "btn": 0, "sx": 0, "sy": 0}

def via_ifr():
    f = via["ifr"] & 0x7F
    return f | (0x80 if f & via["ier"] & 0x7F else 0)

def kbd_command(cmd):
    st["kbd_cmds"] += 1
    if cmd == 0x16:   reply = 0x0B                      # Model
    elif cmd in (0x10, 0x14):                           # Inquiry / Instant
        reply = None
        if script and script[0][0] == "key" and st["slice"] >= a.wait:
            reply = script.pop(0)[1]
            st["key_until"] = st["slice"] + 4            # the mouse waits until the kernel has it
        if reply is None:
            reply = 0x7B                                # nothing to report (after 1/4 s)
    else:
        reply = 0x7B
    via["kbd_reply"] = reply

def via_read(uc, off, size, _):
    reg = (off - 0x1FE) >> 9
    if reg == 0:                                         # ORB: button, X2, Y2
        return (0 if mouse["btn"] else 0x08) | (0x10 if mouse["x2"] else 0) | (0x20 if mouse["y2"] else 0) | 0x80
    if reg == 10:                                        # SR: reading clears the flag
        via["ifr"] &= ~0x04
        v = via["sr"]
        if via["acr"] & 0x1C == 0x0C and via["kbd_reply"] is not None and not via["shift_in"]:
            via["shift_in"] = True                       # starts the shift-in
            via["kbd_due"] = st["slice"] + (1 if via["kbd_reply"] != 0x7B else 3)
        return v
    if reg == 11: return via["acr"]
    if reg == 15: return via["pa"]
    if reg == 13: return via_ifr()
    if reg == 14: return via["ier"] | 0x80
    return 0

def via_write(uc, off, size, value, _):
    reg = (off - 0x1FE) >> 9
    if reg == 10:                                        # SR: writing clears the flag
        via["ifr"] &= ~0x04
        via["sr"] = value
        mode = via["acr"] & 0x1C
        if mode == 0x1C:                                 # shift out under the keyboard clock
            via["shift_in"] = False
            kbd_command(value)
            via["out_due"] = st["slice"] + 1
        elif mode == 0x18:                               # shift out under phi2: done at once
            via["ifr"] |= 0x04
    elif reg == 11: via["acr"] = value
    elif reg == 0: via["snd_on"] = not value & 0x80
    elif reg == 15:
        if (value ^ via["pa"]) & 0x58: sound["page_ok"] = False   # screen or sound page, ROM overlay
        via["pa"] = value
    elif reg == 13: via["ifr"] &= ~(value & 0x7F)
    elif reg == 14:
        if value & 0x80: via["ier"] |= value & 0x7F
        else: via["ier"] &= ~value & 0x7F

def sound_tick():
    buf = mu.mem_read(SNDBUF, 740)
    if any(buf[k] != 0x5A for k in range(1, 740, 2)): sound["pwm_ok"] = False
    if not via["snd_on"]: return
    hi = [buf[k] >= 0x80 for k in range(0, 740, 2)]
    flips = sum(1 for k in range(1, 370) if hi[k] != hi[k - 1])
    if flips:
        sound["frames"] += 1; hz = round(flips * 60 / 2 / 10) * 10
        sound["hz"][hz] = sound["hz"].get(hz, 0) + 1

def via_tick():
    s = st["slice"]
    sound_tick()
    via["ifr"] |= 0x02                                   # VBL
    if s % 60 == 0: via["ifr"] |= 0x01                   # one second
    if via.get("out_due") is not None and s >= via["out_due"]:
        via["out_due"] = None; via["ifr"] |= 0x04        # command shifted out
    if via["kbd_due"] is not None and s >= via["kbd_due"]:
        via["kbd_due"] = None; via["sr"] = via["kbd_reply"]; via["kbd_reply"] = None
        via["shift_in"] = False; via["ifr"] |= 0x04      # reply shifted in

# ---- mouse on SCC DCD + VIA port B -------------------------------------------
def mouse_step():
    """Move one quadrature step toward the script's goto target."""
    if not script or script[0][0] not in ("goto", "button") or st["slice"] < max(a.wait, st.get("key_until", 0)): return
    # a hand on a mouse: at most 16 steps a tick, and a button stays put for 2 ticks
    if mouse.get("tick") != st["slice"]: mouse["tick"] = st["slice"]; mouse["budget"] = 16
    if mouse["budget"] <= 0: return
    mouse["budget"] -= 1
    item = script[0]
    if item[0] == "button":
        if st["slice"] - mouse.get("since", -9) < 2: return
        mouse["since"] = st["slice"]; mouse["btn"] = item[1]; script.pop(0); return
    _, tx, ty = item
    if a.absmouse:                                       # jump there via low memory
        mouse["x"], mouse["y"] = tx, ty
        w16(0x828, ty); w16(0x82A, tx); w16(0x82C, ty); w16(0x82E, tx)
        script.pop(0); return
    if mouse["x"] != tx:                                 # X1 changes; X2 gives direction
        d = 1 if tx > mouse["x"] else -1
        mouse["x1"] ^= 1; mouse["x2"] = mouse["x1"] ^ 1 if d > 0 else mouse["x1"]
        mouse["x"] += d
    elif mouse["y"] != ty:
        d = 1 if ty > mouse["y"] else -1
        mouse["y1"] ^= 1; mouse["y2"] = mouse["y1"] if d > 0 else mouse["y1"] ^ 1
        mouse["y"] += d
    else:
        script.pop(0); mouse["since"] = max(mouse.get("since", -9), st["slice"] - 1)

# Z8530: writes to a control port alternate between the register pointer (in
# WR0) and the register it points at. RR0's DCD bit is latched while DCD's
# interrupt is enabled (WR15 bit 3, as the ROM leaves it) until "reset
# ext/status" (WR0 = 0x10); otherwise it shows the pin as it is.
scc = {c: {"ptr": 0, "wr15": 0x08, "latched": None} for c in (0, 2)}
scc_reads = {"n": 0}
def scc_live(ctl): return mouse["x1"] if ctl == 2 else mouse["y1"]
# the modem port: bytes from the helper arrive at 19200 baud (one every
# 625 budget units, about 1/32 of a tick) into the SCC's 3-byte FIFO
modem = {"proc": None, "pending": bytearray(), "fifo": [], "due": 0, "overrun": 0, "lock": None}
if a.modem:
    import shlex, subprocess, threading
    modem["proc"] = subprocess.Popen(shlex.split(a.modem), stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    modem["lock"] = threading.Lock()
    def _reader():
        while True:
            b = modem["proc"].stdout.read1(256)
            if not b: return
            with modem["lock"]: modem["pending"] += b
    threading.Thread(target=_reader, daemon=True).start()
def modem_tick():
    if not modem["proc"]: return
    now = st["slice"] * 20000 + (20000 - BUDGET["left"])
    with modem["lock"]:
        if not modem["pending"]: modem["due"] = now; return
        while modem["due"] <= now and modem["pending"]:
            if len(modem["fifo"]) < 3: modem["fifo"].append(modem["pending"].pop(0))
            else:
                modem["overrun"] += 1; modem["pending"].pop(0)
                st["stop"] = st["stop"] or "serial overrun: the modem port was not read in time"
            modem["due"] += 625
def scc_read(uc, off, size, _):
    ctl = off - 0xFF8
    if ctl == 6:                                     # channel A data
        modem_tick()
        return modem["fifo"].pop(0) if modem["fifo"] else 0
    if ctl in (0, 2):
        scc_reads["n"] += 1
        if scc_reads["n"] % 4 == 0: mouse_step()       # the kernel sees each step
        c = scc[ctl]; c["ptr"] = 0
        if c["wr15"] & 0x08:
            if c["latched"] is None: c["latched"] = scc_live(ctl)
            dcd = c["latched"]
        else:
            dcd = scc_live(ctl)
        if ctl == 2: modem_tick()
        return 0x04 | (0x08 if dcd else 0) | (0x01 if ctl == 2 and modem["fifo"] else 0)
    return 0
def scc_write(uc, off, size, value, _):
    ctl = off - 0xFF9
    if ctl == 6:                                     # channel A data: to the helper
        if modem["proc"]:
            try: modem["proc"].stdin.write(bytes([value & 0xFF])); modem["proc"].stdin.flush()
            except OSError: pass
        return
    if ctl not in (0, 2): return
    c = scc[ctl]
    if c["ptr"] == 0:
        if value & 0x38 == 0x10: c["latched"] = None   # reset ext/status interrupts
        if value & 0x38 == 0x08: c["ptr"] = (value & 0x07) | 8; return  # point high: WR8-15
        if value & 0x07: c["ptr"] = value & 0x07
        return
    if c["ptr"] == 15: c["wr15"] = value; c["latched"] = None
    c["ptr"] = 0

def iwm_access(off):
    n = (off - 0x1FF) >> 9
    if 0 <= n < 16:
        line = n & ~1
        if n & 1: iwm["lines"] |= 1 << line
        else: iwm["lines"] &= ~(1 << line)
    return n
def iwm_on(): return bool(iwm["lines"] & (1 << 8))
def iwm_read(uc, off, size, _):
    iwm_access(off)
    q6, q7 = iwm["lines"] >> 12 & 1, iwm["lines"] >> 14 & 1
    if q6 and not q7: return (0x20 if iwm_on() else 0) | iwm["mode"]     # status register
    return 0xFF
def iwm_write(uc, off, size, value, _): iwm_access(off)

# ---- the ROM's level-1 (VIA) interrupt handler -------------------------------
def kernel_stage():
    """The progress code the kernel keeps at base-16, once the loader has run."""
    if r32(0x10C) == BUFPTR: return 0
    i = bytes(disk[:1024]).find(struct.pack(">I", 0x12000))
    alen, doff, dlen = struct.unpack_from(">III", disk, i + 4)
    return r32(r32(0x10C) + dlen + alen + 1024 - 16)

def rom_irq(uc):
    pend = via["ifr"] & via["ier"] & 0x7F
    if not pend: return
    st["rom_irqs"] += 1
    if pend & 0x04:
        st["stop"] = "the ROM's keyboard interrupt ran: it would take the keyboard's reply"; return
    if pend & 0x01:
        via["ifr"] &= ~0x01; w32(0x20C, r32(0x20C) + 1)
    if pend & 0x02:
        via["ifr"] &= ~0x02; w32(0x16A, r32(0x16A) + 1)
        if rom["drv_motor"]:                                 # the .Sony driver's VBL task
            rom["idle"] += 1
            if rom["idle"] >= a.motor_timeout:
                rom["drv_motor"] = False; iwm["lines"] &= ~(1 << 8)
        if mouse["btn"] != rom["btn"]:                      # the button: PostEvent
            rom["btn"] = mouse["btn"]
            if r16(0x144) & 0x06:
                st["stop"] = "the ROM posted a mouse event with no event queue (SysEvtMask not 0): crash"; return
        if kernel_stage() >= 0x4001 and mu.mem_read(0x8CD, 1)[0] == 0:
            st["stop"] = "the ROM's cursor task would draw over the kernel's screen (CrsrBusy not set)"; return
    via["ifr"] &= ~(pend & 0x78)

# ---- traps and exceptions ----------------------------------------------------
def trap(uc, intno, _):
    pc = uc.reg_read(UC_M68K_REG_PC)
    for cand in (pc, pc - 2):
        op = r16(cand)
        if op & 0xF000 == 0xA000: break
    else:
        # not an A-line trap: take the exception like a 68000 (vector intno)
        at = pc - 2 if r16(pc - 2) == 0x4AFC else pc
        sp = uc.reg_read(UC_M68K_REG_A7) - 6
        w16(sp, uc.reg_read(UC_M68K_REG_SR)); w32(sp + 2, at)
        uc.reg_write(UC_M68K_REG_A7, sp); uc.reg_write(UC_M68K_REG_SR, 0x2700)
        uc.reg_write(UC_M68K_REG_PC, r32(intno * 4)); st["exceptions"] += 1
        return
    a0 = uc.reg_read(UC_M68K_REG_A0)
    name = {0xA002: "_Read", 0xA003: "_Write"}.get(op)
    if not name:
        st["stop"] = "ROM call 0x%04x at 0x%x: Minux84 should only use _Read and _Write" % (op, cand); uc.emu_stop(); return
    if uc.reg_read(UC_M68K_REG_SR) & 0x0700 or not via["ier"] & 0x02:
        st["stop"] = "%s with interrupts off (pc 0x%x): the ROM's driver would wait forever" % (name, cand); uc.emu_stop(); return
    if rom["drv_motor"] and not iwm_on():
        st["stop"] = "%s while the driver believes the motor runs, but it was switched off" % name; uc.emu_stop(); return
    if a0 & 1:
        st["stop"] = "%s given an odd parameter block 0x%x" % (name, a0); uc.emu_stop(); return
    rom["drv_motor"] = True; rom["idle"] = 0; iwm["lines"] |= 1 << 8
    buf, cnt, off = r32(a0 + 32), r32(a0 + 36), r32(a0 + 46)
    if r16(a0 + 24) != 0xFFFB or r16(a0 + 44) != 1 or off + cnt > len(disk) or cnt % 512 or off % 512:
        w16(a0 + 16, 0xFFCE); uc.reg_write(UC_M68K_REG_D0, 0xFFFFFFCE)
    elif op == 0xA002:
        if buf < SYSHEAP_END or buf + cnt > BUFPTR - 0x100 and buf < SCREEN:
            st["stop"] = "_Read into ROM memory at 0x%x" % buf
        uc.mem_write(buf, bytes(disk[off:off + cnt])); w32(a0 + 40, cnt); w16(a0 + 16, 0)
        uc.reg_write(UC_M68K_REG_D0, 0); st["reads"] += 1
    else:
        if off < 0x12000:
            st["stop"] = "_Write over the kernel or the boot blocks at 0x%x" % off
        disk[off:off + cnt] = bytes(uc.mem_read(buf, cnt)); w32(a0 + 40, cnt); w16(a0 + 16, 0)
        uc.reg_write(UC_M68K_REG_D0, 0); st["writes"] += 1
    uc.reg_write(UC_M68K_REG_PC, cand + 2)

def align(uc, access, addr, size, value, _):
    if size > 1 and addr & 1 and not st["stop"]:
        st["stop"] = "ADDRESS ERROR: %d-byte access at odd address 0x%x (pc 0x%x)" % (size, addr, uc.reg_read(UC_M68K_REG_PC))
        uc.emu_stop()

mu.hook_add(UC_HOOK_INTR, trap)
if not a.fast:
    mu.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, align)
mu.mmio_map(0xEFE000, 0x2000, via_read, None, via_write, None)
mu.mmio_map(0x9FF000, 0x1000, scc_read, None, lambda *x: None, None)
mu.mmio_map(0xBFF000, 0x1000, lambda *x: 0, None, scc_write, None)
mu.mmio_map(0xDFE000, 0x2000, iwm_read, None, iwm_write, None)

# Slices end at the start of a basic block. Stopping after a fixed count of
# instructions can land between a compare and its branch, and Unicorn's m68k
# then resumes with stale condition codes (a loop exits early).
BUDGET = {"left": 0}
def block(uc, addr, size, _):
    BUDGET["left"] -= max(1, size // 3)
    if BUDGET["left"] <= 0: uc.emu_stop()
from unicorn import UC_HOOK_BLOCK
mu.hook_add(UC_HOOK_BLOCK, block)
if a.trace:                      # the loader's placement of the kernel, worked out ahead
    from unicorn import UC_HOOK_CODE
    bb = bytes(disk[:1024]); i = bb.find(struct.pack(">I", 0x12000))
    kmem, = struct.unpack_from(">I", bb, i - 4)
    kb = (((BUFPTR & ~0xFF) - 0x4200) - kmem) & ~0xFF
    syms = elf_symbols(a.elf)
    def tracer(uc, addr, size, n):
        sp = uc.reg_read(UC_M68K_REG_A7)
        print("slice %d mouse %d,%d btn %d: %s(%s)" % (st["slice"], mouse["x"], mouse["y"], mouse["btn"], n, ", ".join(str(struct.unpack(">i", mu.mem_read(sp + 4 * k, 4))[0]) for k in range(1, 4))))
    for n in a.trace.split(","):
        if n in syms: mu.hook_add(UC_HOOK_CODE, tracer, n, kb + syms[n], kb + syms[n])
mu.reg_write(UC_M68K_REG_A7, ROMSTACK)
mu.reg_write(UC_M68K_REG_SR, 0x2000)
pc = bootbuf + 2
for i in range(a.slices):
    st["slice"] = i
    via_tick()
    if script and script[0][0] == "pause" and i >= a.wait:
        if "until" not in st: st["until"] = i + script[0][1]
        elif i >= st["until"]: script.pop(0); del st["until"]
    if mu.reg_read(UC_M68K_REG_SR) & 0x0700 == 0:          # the ROM's handlers run
        rom_irq(mu)
        if st["stop"]: break
    try:
        BUDGET["left"] = 20000
        mu.emu_start(pc, 0xFFFFFFFF)
    except UcError as e:
        st["stop"] = "CPU error %s at 0x%x" % (e, mu.reg_read(UC_M68K_REG_PC)); pc = mu.reg_read(UC_M68K_REG_PC); break
    pc = mu.reg_read(UC_M68K_REG_PC)
    if not st["takeover"] and mu.reg_read(UC_M68K_REG_SR) & 0x0700 == 0x0700 and via["ier"] == 0:
        st["takeover"] = True
    if st["stop"]: break
    if not script:
        if st["idle_from"] is None: st["idle_from"] = i
        elif i - st["idle_from"] > a.settle: st["stop"] = "idle"; break

mouse_ok = None
try:
    syms = elf_symbols(a.elf)
    bb = bytes(disk[:1024]); i = bb.find(struct.pack(">I", 0x12000))   # aoff, then alen, doff, dlen
    alen, _, dlen = struct.unpack_from(">III", bb, i + 4)
    base = r32(0x10C) + dlen + alen + 1024                # BufPtr = data area, app section, loader
    kx, ky = struct.unpack(">hh", mu.mem_read(base + syms["mouse_x"], 2) + mu.mem_read(base + syms["mouse_y"], 2))
    mouse_ok = (kx, ky) == (mouse["x"], mouse["y"])
except (OSError, KeyError, struct.error) as e:
    print("(mouse position not checked: %s)" % e)

fb = bytes(mu.mem_read(SCREEN, 64 * 342))
from PIL import Image
Image.frombytes("1", (512, 342), bytes(b ^ 0xFF for b in fb)).save(a.png)
heap = bytes(mu.mem_read(0x1000, SYSHEAP_END - 0x1000))
ours = lambda ad: 0x1400 <= ad < 0x1404 or bootbuf <= ad < bootbuf + 1024   # written by this script
changed = [0x1000 + i for i, v in enumerate(heap) if v != 0xA5 and not ours(0x1000 + i)]
checks = {
    "system heap untouched": not changed,
    "ROM stack below BufPtr untouched": bytes(mu.mem_read(BUFPTR - 0x200, 0x100)).count(0x3C) == 0x100,
    "ROM memory above BufPtr untouched": bytes(mu.mem_read(BUFPTR, RESERVED)).count(0x5A) == RESERVED,
    "kernel took over (SR 2700, VIA IER off)": st["takeover"],
    "floppy motor off, as the ROM's driver believes": not iwm_on() and not rom["drv_motor"],
    "all input consumed": not script,
    "kernel's mouse position matches the mouse": mouse_ok is not False,
    "sound buffer's motor-speed bytes untouched": sound["pwm_ok"],
    "screen and sound pages, ROM overlay untouched": sound["page_ok"],
}
for k, v in checks.items():
    print(("ok   " if v else "FAIL ") + k)
if script: print("  input left: %s" % script[:6])
try:
    bb = bytes(disk[:1024]); i = bb.find(struct.pack(">I", 0x12000)); alen, _, dlen = struct.unpack_from(">III", bb, i + 4)
    kbase = r32(0x10C) + dlen + alen + 1024
    if st["stop"] and st["stop"] != "idle" and kbase <= pc < kbase + 0x10000:
        best = max(((v, n) for n, v in elf_symbols(a.elf).items() if v <= pc - kbase and not n.startswith(".")), default=None)
        if best: print("pc is in %s+0x%x (kernel offset 0x%x)" % (best[1], pc - kbase - best[0], pc - kbase))
except Exception as e:
    pass
try:
    if a.dump:
        syms = elf_symbols(a.elf)
        for spec in a.dump.split(","):
            n, _, cnt = spec.partition(":"); cnt = int(cnt or 1)
            print("  %s = %s" % (n, [hex(r32(kbase + syms[n] + 4 * k)) for k in range(cnt)]))
        print("  kbase 0x%x" % kbase)
except Exception as e:
    print("(dump failed: %s)" % e)
if a.save_disk:
    open(a.save_disk, "wb").write(bytes(disk))
snd = ("  sound %d frames (%s Hz)" % (sound["frames"], ", ".join(str(h) for h, n in sorted(sound["hz"].items(), key=lambda t: -t[1])[:4]))
       if sound["frames"] else "")
print("RAM %dK  stop: %s  pc 0x%x  reads %d  writes %d  keyboard commands %d  ROM interrupts %d  exceptions %d%s"
      % (a.mem, st["stop"], pc, st["reads"], st["writes"], st["kbd_cmds"], st["rom_irqs"], st["exceptions"], snd))
sys.exit(0 if st["stop"] == "idle" and all(checks.values()) else 1)
