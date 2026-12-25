# Minux84

A small Unix-like desktop operating system for the original 1984 Macintosh
(Motorola 68000, 128K RAM). It boots from a single 400K floppy.

![Minux84 desktop](docs/img/desk.png)

**Version 0.4.2-alpha**. Download from the [`dist/`](dist) folder:

* [`minux84-0.4.2-alpha.dsk`](dist/minux84-0.4.2-alpha.dsk): raw 400K floppy image (emulators)
* [`minux84-0.4.2-alpha.image`](dist/minux84-0.4.2-alpha.image): DiskCopy 4.2 image (writing real floppies)
* [`minux84-sdk-0.4.2-alpha.zip`](dist/minux84-sdk-0.4.2-alpha.zip): SDK for writing your own apps
* [`SHA256SUMS`](dist/SHA256SUMS)

## About the name

Minux84 means "mini Unix for the 1984 Macintosh". It was called Linux84 up to
0.1.6. It does **not** run the Linux kernel. Mainline Linux can run on a 68000
without an MMU, but it needs about 4 MB of RAM: [Nugget Linux](https://github.com/ActionRetro/nugget-linux)
does this on a 4 MB Macintosh Plus. The 1984 Macintosh has 128 KB. Minux84 is
its own 44 KB kernel that brings a Unix look and command set to that machine.

## Features

* Boots from a floppy with its own boot blocks, on a Macintosh with 128K or more.
* **Your files are kept on the floppy.** They live in a 12K data area that the
  boot code reads into memory. File > Save (or `sync` in the Terminal) writes it
  back, and Restart and Shut Down save first. Files can be any size up to the
  free space (`df`, or Get Info on the disk).
* **A System 1 style desktop** in proportional fonts:
  * overlapping windows: drag by the title bar, close with the close box,
    resize with the size box
  * the **Finder**: icons or lists (by name, by size), open folders and
    documents by double-clicking, drag icons into folders or onto the Trash,
    Empty Trash, New Folder; select an icon and type to **rename** it;
    **Get Info** (⌘I) and **Duplicate** (⌘D)
  * **text editing** in documents and the Note Pad: click for the insertion
    point, drag or Shift-click to select, double-click a word; **Cut, Copy,
    Paste, Clear, Select All** through the Clipboard; scroll bars
  * **desk accessories**: Calculator, Note Pad, Alarm Clock, Puzzle and Control
    Panel (the desktop pattern and the speaker volume, saved with your files)
  * **sound** through the built-in speaker: a chord at start-up, a real beep,
    the games' sounds; at volume 0 the menu bar flashes instead
  * menus with command-key shortcuts, check marks and dimmed items; alerts and
    dialogs with rounded buttons; the hourglass pointer while the disk works
* **Apps are read from the floppy when you run them** (16K each), as the
  original system loaded programs:
  * **Paint**: pencil, brush, eraser, spray can, line, paint bucket,
    rectangles and ovals, text, twelve patterns, Undo; saves `.pnt` pictures
  * **CAD**: technical drawings of lines, rectangles, circles, dimensions
    that show their length and labels; select, move, duplicate and delete
    shapes, zoom, a 10 mm grid with snapping; saves `.cad` drawings (a sample
    bracket comes on the disk)
  * **CAD 3D**: wireframe models of boxes, cylinders, cones and spheres,
    drawn in lines like the CAD programs of the 1980s; drag to turn the
    model; hidden lines removed, also between solids; solids can be turned
    and cylinders laid over; isometric/front/top/side views, zoom, exact
    sizes typed in millimetres; saves `.c3d` models
  * **Web**: a text web browser. The Mac has no network, and today's sites
    need encryption a 68000 cannot do, so a helper on a modern computer
    (`tools/m84proxy.py`) joined by a serial cable to the modem port fetches
    the pages (https too) and sends them as text with links (see below)
  * **BASIC**: `PRINT INPUT LET IF/THEN GOTO GOSUB RETURN FOR/NEXT/STEP END
    REM CLS BEEP`, `RND() INT() ABS() CHR$()`, several statements on a line
    with `:`, numbers with three decimals, `NEW LIST RUN SAVE LOAD FILES`; the
    Commodore 64's one-line maze runs as it is (`basic maze.bas`); `PSET LINE
    CIRCLE` draw in the Terminal window and `SOUND` plays a note (`art.bas`,
    `music.bas`)
  * **Bricks** (knock out a wall with a ball and a paddle, mouse-driven) and
    **Mines** (clear a minefield; Shift-click for a flag), with sound
  * `hello` and `sketch`, two small SDK examples
* The Terminal: `ls [-l] cd pwd cat head echo touch mkdir rmdir rm [-r] cp mv
  wc clear uname [-a] whoami hostname date uptime free df sync ps dmesg
  neofetch history about reboot shutdown help`, and `>`/`>>` redirection.
* **SDK** (`sdk/`): write apps in C. API version 2 adds the system fonts,
  alerts, a text-entry dialog, app menus, saving and more; version 3 sound,
  hiding the pointer and the modifier keys.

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

* **Emulator:** open `minux84-0.4.2-alpha.dsk` in a 68000 Macintosh emulator
  such as Mini vMac. You need your own Macintosh ROM file.
* **Real Macintosh:** write `minux84-0.4.2-alpha.image` to a 400K floppy with
  a flux tool (Greaseweazle, FluxEngine) and start the Mac with it inserted.

## The web

1. Join the Mac's modem port (the one with the telephone sign: a 9-pin
   connector on a 128K or 512K, an 8-pin round one on a Plus) to a modern
   computer with a Macintosh serial cable and a USB-serial adapter.
2. On that computer: `pip install pyserial`, then
   `python3 tools/m84proxy.py --port /dev/ttyUSB0` (the adapter's name;
   `COM3` or such on Windows). It talks at 19200 baud.
3. On the Mac, type `web` (or `web some words to search for`). File > Open
   Location (⌘L) takes an address; click an underlined link to follow it;
   ⌘B goes back; Space shows the next screen.

With an emulator that joins the modem port to a TCP socket, run the helper
with `--listen 2323`. Pages come as text only (no pictures, scripts or
forms); sites that need JavaScript do not work. Infinite Mac has no serial
port, so the web app cannot be used there.

## How it boots

1. The disk is a valid 400K MFS volume, so the ROM mounts it.
2. `bbVersion` in the boot blocks is `0x4417`. The `0x44` tells the ROM to run
   our boot code instead of looking for a System file.
3. The boot code places the kernel just below `BufPtr` (the top of memory the
   ROM has not reserved), above the system heap. With the ROM floppy driver
   (`_Read`) it reads the kernel, the app directory and the files' data area,
   relocates the kernel and starts it.
4. The kernel lets the ROM switch the floppy motor off, then takes the machine
   over: it masks interrupts and drives the hardware itself:
   * the keyboard (M0110 protocol on the VIA shift register)
   * the mouse (quadrature on the SCC DCD inputs and VIA port B, or the
     `MTemp`/`RawMouse` globals that emulators with an absolute mouse write)
   * time (the VIA's 60 Hz VBL and 1 Hz flags)
5. For a floppy transfer (saving files, loading an app) it hands the machine
   back to the ROM for a moment, as the original system kept its disk driver
   in ROM: the ROM's interrupt handlers may post no events (`SysEvtMask` 0,
   since there is no event queue) and draw no pointer (`CrsrBusy`), the
   keyboard stays ours, and the kernel waits for the driver to switch the
   motor off before taking the machine again.

The approach follows [Nugget Linux](https://github.com/ActionRetro/nugget-linux),
which runs on a real Mac Plus. Its keyboard and mouse drivers were the
reference for the hardware sequences (Minux84's code is its own).

The desktop's fonts come from the X11 75 dpi bitmap fonts (Adobe/DEC, see
`third_party/README.md`).

## Testing

```bash
make host
```
```bash
python3 tools/regress.py build/minux84.dsk /tmp/shots
```
```bash
python3 tools/emutest.py build/minux84.dsk shot.png --mem 128 --keys 'ls\nhello\nAda\n'
```

`make host` builds a test harness that runs the shell in your terminal.
`tools/emutest.py` boots the real disk image on an emulated 68000 (Unicorn,
`pip install unicorn pillow`), types keys, moves and clicks the mouse, and
saves the screen. `tools/regress.py` runs some twenty such scenarios in
parallel (128K, 512K and 4 MB, quadrature and absolute mouse, saving and
booting the saved floppy again) and makes a contact sheet. The emulator models:

* the ROM: low-memory globals, `_Read` and `_Write`, and its level-1 interrupt
  handler (Ticks, Time, the floppy driver's motor timer)
* the 6522 VIA, with an M0110 keyboard on its shift register
* the Z8530 SCC's DCD latch, with a quadrature mouse
* the IWM's motor lines and status register

A run fails on anything that would crash or confuse a real Mac: a misaligned
word or long access, a write to the ROM's heap, stack or reserved memory, a
disk call with interrupts off, an event the ROM would post with no event
queue, the ROM's pointer drawn over our screen, the motor switched off behind
the driver's back, or a mouse position that differs from the mouse.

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
* **0.4.0**: files are kept on the floppy (a data area the kernel writes back
  through the ROM floppy driver); proportional fonts; text editing with the
  Clipboard; resizable windows; Finder rename, Get Info and Duplicate; Paint;
  CAD and CAD 3D; BASIC and apps are read from the floppy when run (the kernel needs 47K
  instead of 56K); SDK API version 2. Not yet tried on a real Mac: the saving
  path depends on how the ROM's floppy driver behaves, which the emulator only
  models.
* **0.4.1**: CAD, CAD 3D and Web (a text browser through a helper on another
  computer, over the modem port); BASIC 0.3 with decimals, colons, `CHR$`,
  `INT` and a fractional `RND(1)`, so the Commodore 64's one-line maze runs.
  0.4.0 was confirmed to start, and to load programs from the floppy, on
  Infinite Mac (Mac 128K, Snow emulator).
* **0.4.2**: sound (the speaker's square waves in the sound buffer, without
  touching the bytes that set the 400K drive's speed; volume in the Control
  Panel); the games Bricks and Mines; a text tool in Paint; `PSET LINE CIRCLE
  SOUND` in BASIC; SDK API version 3 (`sound`, `cursor`, `mods`). Menus and
  dialogs over an app keep what they cover in the files' free space when the
  app leaves too little room. `button()` keeps counting the mouse's steps, so
  the pointer no longer drifts while an app waits for the button to come up.
  The emulator models the sound buffer and checks that the motor-speed bytes
  are left alone.

If it still crashes, Minux84 shows its own crash screen in place of a Sad Mac:

| Line | Contents |
| --- | --- |
| 1 | stage, kernel base, original BufPtr, SysZone, end of the system heap, SonyVars |
| 2 | D0–D6 |
| 3 | D7, A0–A5 |
| 4 | A6, vector number, then the CPU exception frame |

Stages: `2` loader, `3` relocating, `4xxx` kernel step (`4002` = taking over the
machine), `E` not enough memory, `D000xxxx` disk read error. For an address error
(vector 3), the frame is: status word, access address, instruction, SR, PC.
The `crashtest` command shows this screen on purpose.

See [docs/manual.html](docs/manual.html) for the user's guide.
