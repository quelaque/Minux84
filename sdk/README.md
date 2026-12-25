# Minux84 SDK 0.4.2-alpha

Write your own programs for Minux84 in C, build them with GCC, and put them on a
bootable 400K floppy together with the OS.

## Contents

| Path | What it is |
| --- | --- |
| `include/minux84.h` | The system API (`m84_api`) and constants |
| `lib/crt0.S` | App start-up code (clears `.bss`, calls `main`) |
| `lib/m84rt.c` | `memcpy`, `memset`, 32-bit multiply/divide for the 68000 |
| `lib/app.ld` | Linker script: apps are linked at 0, max 16 KB |
| `tools/reloc.py` | Turns the linked ELF into a relocatable `.m84` app |
| `examples/hello.c` | Text app: prints, reads a line |
| `examples/sketch.c` | Graphics app: draw with the mouse |
| `examples/basic.c` | Minux84 BASIC (an interpreter; files in pieces) |
| `examples/paint.c` | Paint: tools, patterns, its own menus, dialogs, saving |
| `examples/cad.c` | CAD: shapes kept as objects, selection, zoom, grid and snapping |
| `examples/cad3d.c` | CAD 3D: integer 3D wireframe, rotation, back-edge removal |
| `examples/web.c` | Web: a text web browser over the modem port |
| `examples/bricks.c` | Bricks: a game driven by the mouse, the pointer hidden, sound |
| `examples/mines.c` | Mines: a game with Shift-click (`mods`), its own menu |
| `tools/m84proxy.py` | The helper the web app talks to, on the computer at the other end of the cable |
| `rootfs/` | The files a new floppy starts with (`mkdisk.py --root`) |
| `bin/boot.bin`, `bin/kernel.m84` | Prebuilt Minux84 boot block and kernel |
| `tools/mkdisk.py` | Builds the floppy image with your apps |

## Requirements

Any Linux machine with a 68000-capable cross compiler and Python 3:

```bash
sudo apt-get install gcc-m68k-linux-gnu binutils-m68k-linux-gnu python3
```

## Build the examples

```bash
make
```

This compiles every `.c` file in `examples/` into an app and writes
`build/minux84.dsk` (raw) and `build/minux84.image` (DiskCopy 4.2).
Boot the image; then type `ls /apps` and `hello` in the Terminal.

To build your own folder of apps: `make SRC=myapps` (one `.c` file = one app,
the file name is the command name, max 15 characters, max 20 apps).

## Writing an app

```c
#include <minux84.h>

int main(const m84_api *os, int argc, char **argv)
{
    os->puts("Hello, Macintosh!\n");
    return 0;
}
```

* There is no C library. Use the `os` table for all I/O.
* Keep the SDK's compiler flags. `-fno-store-merging -fdisable-tree-bswap` stop
  GCC from merging byte accesses into word or long accesses at odd addresses,
  which crash a 68000 (address error).
* `int` is 32 bits. Multiply and divide work through `lib/m84rt.c`.
* Code + data + `.bss` must fit in 16 KB. The stack is shared with the system.
  Menus and dialogs keep what they cover in the part of the 16 KB your app
  does not use; if it does not fit, the area is left white and your app
  should redraw it (Paint keeps a copy of its picture for this).
* Draw anywhere on the 512x342 screen. Call `os->redraw()` before returning if
  you painted outside the Terminal window.

## API reference

Version 1:

| Call | Does |
| --- | --- |
| `putc(c)`, `puts(s)`, `putn(n)` | Write to the Terminal |
| `getline(buf, max)` | Read a line (blocking) |
| `getkey()` / `pollkey()` | Read a key / -1 if none |
| `clear()` | Clear the Terminal |
| `fill(x0,y0,x1,y1,pat)` | Fill a rectangle: `M84_WHITE`, `M84_BLACK`, `M84_GRAY`, `M84_LTGRAY` |
| `invert(...)`, `frame(...)` | Invert / outline a rectangle |
| `text(col, y, s)` | Draw 8x8 text at column `col` (x = col*8) |
| `ticks()` | 1/60 s ticks since the kernel started |
| `mouse(&x,&y)`, `button()` | Mouse position and button (both keep the mouse tracked: call them while you wait) |
| `fread(path,buf,max)`, `fwrite(path,buf,len)` | Read / replace a whole file (-1: no such file, or the disk is full) |
| `beep()` | The beep (at volume 0, the menu bar flashes) |
| `screen()` | Raw framebuffer (64 bytes per row, 1 = black); hides the pointer |
| `redraw()` | Repaint the desktop |
| `random(n)` | Random number 0..n-1 |

Version 2 (Minux84 0.4; check `os->version >= 2`):

| Call | Does |
| --- | --- |
| `pollkey2()` | A key, with `M84_CMD` set if Command was down; -1 if none |
| `brk()` | 1 if Command-period was typed (other keys wait for `getline`) |
| `text2(x,y,s,font,white)` | Text at any x; `M84_FONT_SYSTEM`, `M84_FONT_SMALL`, `M84_FONT_MONO`; returns the end x |
| `textwidth(s,font)` | Width of a string in pixels |
| `alert(l1,l2,cancel)` | An alert with OK (and Cancel); 1 = OK |
| `ask(prompt,buf,max)` | A dialog with a text field; `buf` holds the default; 1 = OK |
| `sync()` | Write all files to the floppy: 0, or the disk error (-44: locked) |
| `fread_at(path,off,buf,max)` | Read part of a file |
| `fappend(path,buf,len)` | Add to the end of a file |
| `shell(cmd)` | Run a Terminal command (not an app) |
| `busy(on)` | The hourglass pointer |
| `menubar(titles,items)` | Show your own menus (lists end with 0; `"(Cut|X"` disabled, `"!Grid"` checked, `"-"` a line) |
| `menuselect(x,y)` | For a click in the menu bar: pull the menu down; returns menu*256+item or -1 |
| `ser_open(baud)`, `ser_put(c)`, `ser_get()` | The modem port, polled (9600, 19200, 57600 baud, 8N1); the SCC keeps 3 bytes, so read often or use flow control |

Version 3 (Minux84 0.4.2; check `os->version >= 3`):

| Call | Does |
| --- | --- |
| `sound(hz,ticks)` | A square wave of `hz` (20 to 11000) for `ticks` 60ths of a second, at the Control Panel's volume; returns when it is over (also at volume 0, in silence) |
| `cursor(show)` | 0 hides the pointer (games), 1 shows it again; it comes back when the app quits |
| `mods()` | The keys held now: `M84_SHIFT`, `M84_COMMAND`, `M84_OPTION`, `M84_CAPSLOCK` |

Files live in memory until `sync()` (or the user's Save) writes them to the
floppy. The table is passed to `main`. The kernel also keeps a pointer to it 4 bytes after its own start.

## Memory map

Minux84 leaves the ROM's low memory and system heap alone and places itself
below `BufPtr`, so the same disk runs on 128K, 512K and Plus machines. From the
top of RAM down:

| Area | Size |
| --- | --- |
| Screen buffer | 21.3 KB (ROM) |
| Free, for the ROM | 0.5 KB |
| App area (the running app; else the bits under menus and dialogs) | 16 KB |
| Kernel (code, data) | about 48 KB |
| Boot loader copy | 1 KB |
| App directory | 0.5 KB |
| Files' data area (header, 48 file entries, 10.7 KB pool) | 12 KB |
| Stack | grows down from here, at least 3 KB above the system heap |

Apps and the kernel are linked at address 0 and carry a relocation table
(`tools/reloc.py`, 16-bit entries: offset / 2); the loader adds the load
address to each entry.

## Floppy layout

The disk is a valid 400K MFS volume named `Minux84`, so every 68000 Mac ROM
mounts it before running the boot blocks. One invisible file, `Minux84 System`,
holds the payload.

| Offset | Content |
| --- | --- |
| 0 | Boot blocks (1 KB, `bbVersion` 0x4417 so the ROM runs our code) |
| 1 KB | MFS volume info and block map |
| 2 KB | MFS file directory |
| 8 KB (`0x2000`) | Kernel blob: image, relocations |
| 72 KB (`0x12000`) | App directory (`M84APPS`, 20 entries) |
| 72.5 KB | Apps, 512-byte aligned (read when run) |
| after the apps | The files' data area (12 KB), read at start-up, written by Save |

Status: alpha. Tested with the emulator scenarios in `tools/regress.py`. Not
yet tested on real hardware.
