# Linux84

A small Unix-like desktop operating system for the original 1984 Macintosh
(Motorola 68000, 128K RAM). It boots from a single 400K floppy.

![Linux84 desktop](docs/img/desk.png)

**Version 0.1.0-alpha**. Downloads are on the GitHub Releases page:

* `linux84-0.1.0-alpha.dsk`: raw 400K floppy image (emulators)
* `linux84-0.1.0-alpha.image`: DiskCopy 4.2 image (writing real floppies)
* `linux84-sdk-0.1.0-alpha.zip`: SDK for writing your own apps

## About the name

Linux84 does **not** run the Linux kernel. Linux needs at least 2–4 MB of RAM
and a 68020/68030 with an MMU. The 1984 Macintosh has 128 KB and a 68000.
Linux84 is its own 22 KB kernel that brings the Linux look and command set
to that machine.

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

* **Emulator:** open `linux84-0.1.0-alpha.dsk` in a 68000 Macintosh emulator
  such as Mini vMac. You need your own Macintosh ROM file.
* **Real Macintosh:** write `linux84-0.1.0-alpha.image` to a 400K floppy with
  a flux tool (Greaseweazle, FluxEngine) and start the Mac with it inserted.

## Status

Alpha. The shell and BASIC are tested with the host harness. The floppy boot,
the ROM keyboard/mouse events and app loading have not been tested on real
hardware or an emulator yet.

See [docs/manual.html](docs/manual.html) for the user's guide.
