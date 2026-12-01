# Linux84 SDK 0.1.0-alpha - build apps and a bootable floppy with them.
#   make                    build every app in $(SRC) and build/linux84.dsk
#   make SRC=myapps         use your own source folder (one .c file = one app)
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 -Wall -Iinclude
SRC    ?= examples
APPS    = $(basename $(notdir $(wildcard $(SRC)/*.c)))

all: build/linux84.dsk

build/%.bin: $(SRC)/%.c lib/crt0.S lib/l84rt.c lib/app.ld include/linux84.h
	mkdir -p build
	$(CC) $(CFLAGS) -T lib/app.ld -Wl,--no-dynamic-linker -static lib/crt0.S lib/l84rt.c $< -o build/$*.elf
	$(OBJCOPY) -O binary build/$*.elf $@

build/linux84.dsk: $(APPS:%=build/%.bin)
	python3 tools/mkdisk.py bin/boot.bin bin/kernel.bin build/linux84 $^

clean:
	rm -rf build
