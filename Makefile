CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic \
          -fomit-frame-pointer --param=min-pagesize=0 -Wall -Wno-misleading-indentation -Wno-unused-function
B = build

all: $(B)/linux84.dsk

$(B):
	mkdir -p $(B)

src/font.h: tools/mkfont.py
	python3 tools/mkfont.py $@

$(B)/boot.bin: src/boot.S | $(B)
	$(CC) -m68000 -c $< -o $(B)/boot.o
	$(OBJCOPY) -O binary -j .text $(B)/boot.o $@

$(B)/kernel.bin: src/start.S src/kernel.c src/font.h src/link.ld | $(B)
	$(CC) $(CFLAGS) -c src/start.S -o $(B)/start.o
	$(CC) $(CFLAGS) -c src/kernel.c -o $(B)/kernel.o
	$(CC) $(CFLAGS) -T src/link.ld -Wl,--no-dynamic-linker -static \
	      $(B)/start.o $(B)/kernel.o -o $(B)/kernel.elf
	$(OBJCOPY) -O binary $(B)/kernel.elf $@

$(B)/linux84.dsk: $(B)/boot.bin $(B)/kernel.bin tools/mkdisk.py
	python3 tools/mkdisk.py $(B)/boot.bin $(B)/kernel.bin $(B)/linux84

clean:
	rm -rf $(B)
