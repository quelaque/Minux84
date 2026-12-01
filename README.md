# Linux84

A small Unix-like desktop operating system for the original 1984 Macintosh
(Motorola 68000, 128K RAM). It boots from a single 400K floppy.

![Linux84 desktop](docs/img/desk.png)

**Version 0.1.4-alpha**. Download from the [`dist/`](dist) folder:

* [`linux84-0.1.4-alpha.dsk`](dist/linux84-0.1.4-alpha.dsk): raw 400K floppy image (emulators)
* [`linux84-0.1.4-alpha.image`](dist/linux84-0.1.4-alpha.image): DiskCopy 4.2 image (writing real floppies)
* [`linux84-sdk-0.1.4-alpha.zip`](dist/linux84-sdk-0.1.4-alpha.zip): SDK for writing your own apps
* [`SHA256SUMS`](dist/SHA256SUMS)

## About the name

Linux84 does **not** run the Linux kernel. Mainline Linux can run on a 68000
without an MMU, but it needs about 4 MB of RAM: [Nugget Linux](https://github.com/ActionRetro/nugget-linux)
does this on a 4 MB Macintosh Plus. The 1984 Macintosh has 128 KB. Linux84 is
its own 22 KB kernel that brings the Linux look and command set to that machine.

## Features

* Boots from floppy with its own boot blocks. The kernel and apps are loaded
  through the ROM floppy driver.
* Classic desktop: menu bar (File, Edit, View, Special), pull-down menus, clock,
  disk and Trash icons, a Terminal window, mouse pointer, About box.
* Shell commands: `ls [-l] cd pwd cat head echo touch mkdir rmdir rm [-r] cp mv
  wc clear uname [-a] whoami hostname date uptime free df ps dmesg neofetch
  history about reboot shutdown help`. Redirect output with `>` and `>>`.
* **Linux84 BASIC**, an integer BASIC with `PRINT INPUT LET IF/THEN GOTO GOSUB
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

`make` builds `build/linux84.dsk`. `make release` also fills `dist/` with the
release files and the SDK zip. `make host` builds a test harness that runs the
shell and BASIC in your terminal.

## Run

* **Emulator:** open `linux84-0.1.4-alpha.dsk` in a 68000 Macintosh emulator
  such as Mini vMac. You need your own Macintosh ROM file.
* **Real Macintosh:** write `linux84-0.1.4-alpha.image` to a 400K floppy with
  a flux tool (Greaseweazle, FluxEngine) and start the Mac with it inserted.

## How it boots

1. The disk is a valid 400K MFS volume, so the ROM mounts it.
2. `bbVersion` in the boot blocks is `0x4417`. The `0x44` tells the ROM to run
   our boot code instead of looking for a System file.
3. The boot code places the kernel just below `BufPtr` (the top of memory the
   ROM has not reserved), above the system heap, then lowers `BufPtr` past it.
   It reads the kernel with the ROM floppy driver and relocates it.
4. The kernel keeps using the ROM's event queue (keyboard, mouse) and floppy driver.

The boot method follows [Nugget Linux](https://github.com/ActionRetro/nugget-linux),
which is known to boot on a real Mac Plus.

## Testing

```bash
make host
```
```bash
python3 tools/emutest.py build/linux84.dsk shot.png --mem 128 --keys 'ls\nhello\nAda\n'
```

`make host` builds a test harness that runs the shell and BASIC in your terminal.
`tools/emutest.py` boots the real disk image on an emulated 68000 (Unicorn,
`pip install unicorn pillow`). A small fake ROM provides the low-memory
globals, `_Read`, `_GetOSEvent` and `_SysBeep`. The script types the given keys
and saves the screen. It checks 128K, 512K and 4 MB layouts and confirms the
ROM's system heap is never overwritten.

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
* **0.1.4**: 0.1.3 crashed inside `_InitEvents` (stage `5A06D`, ApplZone
  `FFFFFFFF`). InitEvents allocates with NewPtr in `TheZone`, and at boot the
  application heap does not exist yet. The kernel now points `TheZone` at the
  system heap for the call.

If it still crashes, Linux84 shows its own crash screen in place of a Sad Mac:

| Line | Contents |
| --- | --- |
| 1 | stage, kernel base, original BufPtr, SysZone, ApplZone, SonyVars |
| 2 | D0–D6 |
| 3 | D7, A0–A5 |
| 4 | A6, vector number, then the CPU exception frame |

Stages: `2` loader, `3` relocating, `4xxx` kernel step, `5Axxx` inside ROM trap
`Axxx`, `E` not enough memory, `D000xxxx` disk read error. For an address error
(vector 3), the frame is: status word, access address, instruction, SR, PC.
The `crashtest` command shows this screen on purpose.

See [docs/manual.html](docs/manual.html) for the user's guide.
