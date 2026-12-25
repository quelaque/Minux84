# Minux84 SDK 0.4.1-alpha - build apps and a bootable floppy with them.
#   make                    build every app in $(SRC) and build/minux84.dsk
#   make SRC=myapps         use your own source folder (one .c file = one app)
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 \
          -fno-store-merging -fdisable-tree-bswap -fno-tree-loop-distribute-patterns -Wall -Iinclude
LDFLAGS = -T lib/app.ld -Wl,-q -Wl,--no-dynamic-linker -static
SRC    ?= examples
APPS    = $(basename $(notdir $(wildcard $(SRC)/*.c)))

all: build/minux84.dsk

build/%.m84: $(SRC)/%.c lib/crt0.S lib/m84rt.c lib/app.ld include/minux84.h
	mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) lib/crt0.S lib/m84rt.c $< -o build/$*.elf
	python3 tools/reloc.py build/$*.elf $@

build/minux84.dsk: $(APPS:%=build/%.m84)
	python3 tools/mkdisk.py --root rootfs --version sdk bin/boot.bin bin/kernel.m84 build/minux84 $^

clean:
	rm -rf build
