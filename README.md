# Linux84

A small Unix-like desktop operating system for the original 1984 Macintosh
(Motorola 68000, 128K RAM). It boots from a single 400K floppy.

![Linux84 desktop](docs/img/desk.png)

**Version 0.1.1-alpha**. Download from the [`dist/`](dist) folder:

* [`linux84-0.1.1-alpha.dsk`](dist/linux84-0.1.1-alpha.dsk): raw 400K floppy image (emulators)
* [`linux84-0.1.1-alpha.image`](dist/linux84-0.1.1-alpha.image): DiskCopy 4.2 image (writing real floppies)
* [`linux84-sdk-0.1.1-alpha.zip`](dist/linux84-sdk-0.1.1-alpha.zip): SDK for writing your own apps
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

* **Emulator:** open `linux84-0.1.1-alpha.dsk` in a 68000 Macintosh emulator
  such as Mini vMac. You need your own Macintosh ROM file.
* **Real Macintosh:** write `linux84-0.1.1-alpha.image` to a 400K floppy with
  a flux tool (Greaseweazle, FluxEngine) and start the Mac with it inserted.

## How it boots

1. The disk is a valid 400K MFS volume, so the ROM mounts it.
2. `bbVersion` in the boot blocks is `0x4417`. The `0x44` tells the ROM to run
   our boot code instead of looking for a System file.
3. The boot code places the kernel just below the screen buffer. This keeps it
   clear of the ROM's low memory and system heap on 128K, 512K and Plus machines.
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
relocation, desktop, shell, BASIC and SDK apps all run. Not yet tested on a real
Macintosh or in a full emulator such as Mini vMac or MAME. The 0.1.0-alpha disk
from the first upload did not boot, for three reasons: the boot code was not
marked executable, the disk had no volume for the ROM to mount, and the boot
code had a bad address. 0.1.1-alpha fixes all three.

See [docs/manual.html](docs/manual.html) for the user's guide.
