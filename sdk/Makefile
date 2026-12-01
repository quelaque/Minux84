# Linux84 SDK 0.1.5-alpha - build apps and a bootable floppy with them.
#   make                    build every app in $(SRC) and build/linux84.dsk
#   make SRC=myapps         use your own source folder (one .c file = one app)
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 \
          -fno-store-merging -fdisable-tree-bswap -fno-tree-loop-distribute-patterns -Wall -Iinclude
LDFLAGS = -T lib/app.ld -Wl,-q -Wl,--no-dynamic-linker -static
SRC    ?= examples
APPS    = $(basename $(notdir $(wildcard $(SRC)/*.c)))

all: build/linux84.dsk

build/%.l84: $(SRC)/%.c lib/crt0.S lib/l84rt.c lib/app.ld include/linux84.h
	mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) lib/crt0.S lib/l84rt.c $< -o build/$*.elf
	python3 tools/reloc.py build/$*.elf $@

build/linux84.dsk: $(APPS:%=build/%.l84)
	python3 tools/mkdisk.py bin/boot.bin bin/kernel.l84 build/linux84 $^

clean:
	rm -rf build
