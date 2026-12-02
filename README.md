# Minux84

A small Unix-like desktop operating system for the original 1984 Macintosh
(Motorola 68000, 128K RAM). It boots from a single 400K floppy.

![Minux84 desktop](docs/img/desk.png)

**Version 0.3.0-alpha**. Download from the [`dist/`](dist) folder:

* [`minux84-0.3.0-alpha.dsk`](dist/minux84-0.3.0-alpha.dsk): raw 400K floppy image (emulators)
* [`minux84-0.3.0-alpha.image`](dist/minux84-0.3.0-alpha.image): DiskCopy 4.2 image (writing real floppies)
* [`minux84-sdk-0.3.0-alpha.zip`](dist/minux84-sdk-0.3.0-alpha.zip): SDK for writing your own apps
* [`SHA256SUMS`](dist/SHA256SUMS)

## About the name

Minux84 means "mini Unix for the 1984 Macintosh". It was called Linux84 up to
0.1.6. It does **not** run the Linux kernel. Mainline Linux can run on a 68000
without an MMU, but it needs about 4 MB of RAM: [Nugget Linux](https://github.com/ActionRetro/nugget-linux)
does this on a 4 MB Macintosh Plus. The 1984 Macintosh has 128 KB. Minux84 is
its own 24 KB kernel that brings a Unix look and command set to that machine.

## Features

* Boots from floppy with its own boot blocks. The kernel and apps are loaded
  through the ROM floppy driver.
* The Minux84 logo: a compact computer with a `>_` prompt on its screen
  (`docs/logo.txt`, `src/logo.h`), in the menu bar, the start-up screen and About.
* **A System 1 style desktop**:
  * overlapping windows you drag by the title bar and close with the close box;
    the active one has the striped title bar
  * a **Finder**: double-click the disk to see folders as icons (or by name, or
    by size), double-click a folder to open it, a document to edit it, a `.bas`
    program or an app to run it; drag icons into folders or onto the Trash, and
    Special > Empty Trash (with a confirmation box); File > New Folder
  * **desk accessories** in the logo menu: Calculator, Note Pad, Alarm Clock,
    Puzzle and Control Panel (desktop pattern)
  * menus with command-key shortcuts (⌘O, ⌘W, ⌘N, ⌘T), shown in the menus
  * the Terminal is a window like the others: move it, close it, reopen it
    from the File menu or the Terminal icon
* Shell commands: `ls [-l] cd pwd cat head echo touch mkdir rmdir rm [-r] cp mv
  wc clear uname [-a] whoami hostname date uptime free df ps dmesg neofetch
  history about reboot shutdown help`. Redirect output with `>` and `>>`.
* **Minux84 BASIC**, an integer BASIC with `PRINT INPUT LET IF/THEN GOTO GOSUB
  RETURN FOR/NEXT/STEP END REM CLS BEEP RND() ABS()` and `NEW LIST RUN SAVE LOAD`.
* **SDK**: write apps in C (`sdk/`). Apps on the floppy show up in `/apps` and
  run by name.
* RAM filesystem: `/bin /etc /home/user /apps /tmp /dev`.

## Build

```bash
sudo apt-get install gcc-m68k-linux-gnu binutils-m68k-linux-gnu python3 zip
```
```bash
make
```
```bash
make release
```

`make` builds `build/minux84.dsk`. `make release` also fills `dist/` with the
release files and the SDK zip. `make host` builds a test harness that runs the
shell and BASIC in your terminal.

## Run

* **Emulator:** open `minux84-0.3.0-alpha.dsk` in a 68000 Macintosh emulator
  such as Mini vMac. You need your own Macintosh ROM file.
* **Real Macintosh:** write `minux84-0.3.0-alpha.image` to a 400K floppy with
  a flux tool (Greaseweazle, FluxEngine) and start the Mac with it inserted.

## How it boots

1. The disk is a valid 400K MFS volume, so the ROM mounts it.
2. `bbVersion` in the boot blocks is `0x4417`. The `0x44` tells the ROM to run
   our boot code instead of looking for a System file.
3. The boot code places the kernel just below `BufPtr` (the top of memory the
   ROM has not reserved), above the system heap. It reads the kernel and all
   apps with the ROM floppy driver (`_Read`), relocates the kernel and starts it.
4. The kernel takes the machine over. It masks interrupts and turns off the
   VIA interrupts and the floppy motor. From then on it makes **no ROM calls**.
   It drives the hardware itself:
   * the keyboard (M0110 protocol on the VIA shift register)
   * the mouse (quadrature on the SCC DCD inputs and VIA port B, or the
     `MTemp`/`RawMouse` globals that emulators with an absolute mouse write)
   * time (the VIA's 60 Hz VBL and 1 Hz flags)

The approach follows [Nugget Linux](https://github.com/ActionRetro/nugget-linux),
which runs on a real Mac Plus. Its keyboard and mouse drivers were the
reference for the hardware sequences (Minux84's code is its own).

## Testing

```bash
make host
```
```bash
python3 tools/emutest.py build/minux84.dsk shot.png --mem 128 --keys 'ls\nhello\nAda\n'
```

`make host` builds a test harness that runs the shell and BASIC in your terminal.
`tools/emutest.py` boots the real disk image on an emulated 68000 (Unicorn,
`pip install unicorn pillow`). It models:

* the ROM at boot: low-memory globals and `_Read`
* the 6522 VIA, with an M0110 keyboard on its shift register
* the Z8530 SCC's DCD latch, with a quadrature mouse
* the IWM

It types keys, moves and clicks the mouse, and saves the screen. The run fails
if any of these happens:

* any other ROM call
* a misaligned word/long access
* a write to the ROM's heap, stack or reserved memory
* a mismatch between the kernel's mouse position and the mouse

## Status

Alpha. Tested with the host harness and the 68000 emulation above: boot blocks,
relocation, desktop, menus, shell, BASIC and SDK apps all run, and every memory
access is checked for 68000 alignment. Not yet confirmed on a real Macintosh.

History:

* **0.1.0**: did not boot. The boot code was not marked executable, the disk had
  no volume for the ROM to mount, and the boot code had an unrelocated address.
* **0.1.1**: booted to a Sad Mac `0F0002` (address error) on a Mac 128K.
* **0.1.2**: Ubuntu's `m68k-linux-gnu-gcc` assumes misaligned word and long
  accesses are fine, which is wrong for the 68000. It merged byte loads into
  `move.l` at odd addresses. The build now uses `-fno-store-merging
  -fdisable-tree-bswap` and pads relocation tables to 4 bytes. The emulator test
  checks alignment. Memory is now placed below `BufPtr`, the Mac's top of free
  memory, instead of directly below the screen.
* **0.1.3**: 0.1.2 crashed (`0000BF00`, address error at ROM `403808` in a
  level-1 interrupt). Boot code marked `0x44` replaces the ROM's own boot code,
  and that ROM code is what sets up the event queue. The first key press or
  mouse event then crashed the ROM's interrupt handler. The kernel now calls
  `_InitEvents` itself. The 8K below `BufPtr` (the ROM's stack at boot) is left
  alone. The crash screen shows all registers.
* **0.1.4**: still crashed inside `_InitEvents`, at the same ROM address.
  Each fix to the ROM event setup was a guess about undocumented ROM state.
* **0.1.5**: a change of approach, following Nugget Linux. The ROM is used only
  to read the disk at boot. After that the kernel masks interrupts and drives
  the keyboard, mouse and timing itself, from documented hardware protocols.
  The emulator test now models that hardware rather than ROM calls.
* **0.1.6**: 0.1.5 booted on Infinite Mac with a working keyboard and mouse
  button, but the pointer did not move. Emulators with an "absolute" mouse
  (Mini vMac, Infinite Mac) write the position into the low-memory globals
  `MTemp`/`RawMouse` instead of making quadrature signals. The kernel now
  reads both: the signals on a real Mac, the globals in such emulators.
* **0.2.0**: renamed from Linux84 to Minux84. The SDK header is `minux84.h`,
  the API prefix is `m84_`/`M84_`, and apps are `.m84` files. Apps built with
  the 0.1 SDK must be rebuilt.
* **0.3.0**: System 1 style desktop: windows, Finder, Trash, desk accessories,
  command-key shortcuts. Fixed in `emutest.py`: stopping the 68000 after a fixed
  number of instructions could land between a compare and its branch, and
  Unicorn then resumed with the wrong condition codes; slices now end at basic
  blocks.

If it still crashes, Minux84 shows its own crash screen in place of a Sad Mac:

| Line | Contents |
| --- | --- |
| 1 | stage, kernel base, original BufPtr, SysZone, ApplZone, SonyVars |
| 2 | D0–D6 |
| 3 | D7, A0–A5 |
| 4 | A6, vector number, then the CPU exception frame |

Stages: `2` loader, `3` relocating, `4xxx` kernel step (`4001` = taking over the
machine), `E` not enough memory, `D000xxxx` disk read error. For an address error
(vector 3), the frame is: status word, access address, instruction, SR, PC.
The `crashtest` command shows this screen on purpose.

See [docs/manual.html](docs/manual.html) for the user's guide.
