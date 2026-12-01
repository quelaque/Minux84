# Linux84 SDK 0.1.6-alpha

Write your own programs for Linux84 in C, build them with GCC, and put them on a
bootable 400K floppy together with the OS.

## Contents

| Path | What it is |
| --- | --- |
| `include/linux84.h` | The system API (`l84_api`) and constants |
| `lib/crt0.S` | App start-up code (clears `.bss`, calls `main`) |
| `lib/l84rt.c` | `memcpy`, `memset`, 32-bit multiply/divide for the 68000 |
| `lib/app.ld` | Linker script: apps are linked at 0, max 16 KB |
| `tools/reloc.py` | Turns the linked ELF into a relocatable `.l84` app |
| `examples/hello.c` | Text app: prints, reads a line |
| `examples/sketch.c` | Graphics app: draw with the mouse |
| `bin/boot.bin`, `bin/kernel.l84` | Prebuilt Linux84 boot block and kernel |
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
`build/linux84.dsk` (raw) and `build/linux84.image` (DiskCopy 4.2).
Boot the image; then type `ls /apps` and `hello` in the Terminal.

To build your own folder of apps: `make SRC=myapps` (one `.c` file = one app,
the file name is the command name, max 15 characters, max 20 apps).

## Writing an app

```c
#include <linux84.h>

int main(const l84_api *os, int argc, char **argv)
{
    os->puts("Hello, Macintosh!\n");
    return 0;
}
```

* There is no C library. Use the `os` table for all I/O.
* Keep the SDK's compiler flags. `-fno-store-merging -fdisable-tree-bswap` stop
  GCC from merging byte accesses into word or long accesses at odd addresses,
  which crash a 68000 (address error).
* `int` is 32 bits. Multiply and divide work through `lib/l84rt.c`.
* Code + data + `.bss` must fit in 16 KB. The stack is shared with the system.
* Draw anywhere on the 512x342 screen. Call `os->redraw()` before returning if
  you painted outside the Terminal window.

## API reference (version 1)

| Call | Does |
| --- | --- |
| `putc(c)`, `puts(s)`, `putn(n)` | Write to the Terminal |
| `getline(buf, max)` | Read a line (blocking) |
| `getkey()` / `pollkey()` | Read a key / -1 if none |
| `clear()` | Clear the Terminal |
| `fill(x0,y0,x1,y1,pat)` | Fill a rectangle: `L84_WHITE`, `L84_BLACK`, `L84_GRAY`, `L84_LTGRAY` |
| `invert(...)`, `frame(...)` | Invert / outline a rectangle |
| `text(col, y, s)` | Draw text at column `col` (x = col*8) |
| `ticks()` | 1/60 s ticks since the kernel started |
| `mouse(&x,&y)`, `button()` | Mouse position and button |
| `fread(path,buf,max)`, `fwrite(path,buf,len)` | RAM filesystem (max 320 bytes per file) |
| `beep()` | Flashes the screen (no ROM sound after start-up) |
| `screen()` | Raw framebuffer (64 bytes per row, 1 = black) |
| `redraw()` | Repaint the desktop |
| `random(n)` | Random number 0..n-1 |

The table is passed to `main`. The kernel also keeps a pointer to it 4 bytes after its own start.

## Memory map

Linux84 leaves the ROM's low memory and system heap alone and places itself
below `BufPtr`, so the same disk runs on 128K, 512K and Plus machines. Every app
is read into memory at boot; after that no ROM calls are made. From the top of
RAM down:

| Area | Size |
| --- | --- |
| Screen buffer | 21.3 KB (ROM) |
| Left free for the ROM's boot stack | 8 KB |
| App area | 16 KB |
| Kernel (code, data, RAM filesystem) | about 48 KB |
| Boot loader copy | 1 KB |
| App section (directory and apps, from the disk) | a few KB |
| Stack | grows down from here |

Apps and the kernel are linked at address 0 and carry a relocation table
(`tools/reloc.py`); the loader adds the load address to each entry.

## Floppy layout

The disk is a valid 400K MFS volume named `Linux84`, so every 68000 Mac ROM
mounts it before running the boot blocks. One invisible file, `Linux84 System`,
holds the payload.

| Offset | Content |
| --- | --- |
| 0 | Boot blocks (1 KB, `bbVersion` 0x4417 so the ROM runs our code) |
| 1 KB | MFS volume info and block map |
| 2 KB | MFS file directory |
| 8 KB (`0x2000`) | Kernel blob: image, relocations |
| 72 KB (`0x12000`) | App directory (`L84APPS`, 20 entries) |
| 72.5 KB | Apps, 512-byte aligned |

Status: alpha. Built and tested with the host harness. Not yet tested on real
hardware or an emulator.
