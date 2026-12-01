# Linux84 SDK 0.1.0-alpha

Write your own programs for Linux84 in C, build them with GCC, and put them on a
bootable 400K floppy together with the OS.

## Contents

| Path | What it is |
| --- | --- |
| `include/linux84.h` | The system API (`l84_api`) and constants |
| `lib/crt0.S` | App start-up code (clears `.bss`, calls `main`) |
| `lib/l84rt.c` | `memcpy`, `memset`, 32-bit multiply/divide for the 68000 |
| `lib/app.ld` | Linker script: apps live at `0x14000`, max 16 KB |
| `examples/hello.c` | Text app: prints, reads a line |
| `examples/sketch.c` | Graphics app: draw with the mouse |
| `bin/boot.bin`, `bin/kernel.bin` | Prebuilt Linux84 boot block and kernel |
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
| `ticks()` | 1/60 s ticks since boot |
| `mouse(&x,&y)`, `button()` | Mouse position and button |
| `fread(path,buf,max)`, `fwrite(path,buf,len)` | RAM filesystem (max 320 bytes per file) |
| `beep()` | System beep |
| `screen()` | Raw framebuffer (64 bytes per row, 1 = black) |
| `redraw()` | Repaint the desktop |
| `random(n)` | Random number 0..n-1 |

The kernel also stores a pointer to this table at address `0x8004`.

## Memory map

| Address | Use |
| --- | --- |
| `0x7800` | Boot loader (copied from the boot blocks) |
| `0x8000` – `0x13FFF` | Kernel code, data, RAM filesystem |
| `0x14000` – `0x17FFF` | Your app |
| `0x18000` – screen | Stack |

## Floppy layout

| Offset | Content |
| --- | --- |
| 0 | Boot blocks (1 KB) |
| 1 KB | Kernel (up to 63 KB) |
| 64 KB | App directory (`L84APPS`, 20 entries) |
| 64.5 KB | App binaries, 512-byte aligned |

Status: alpha. Built and tested with the host harness. Not yet tested on real
hardware or an emulator.
