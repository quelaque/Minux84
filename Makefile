VERSION = 0.4.2-alpha
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 \
          -fno-store-merging -fdisable-tree-bswap -fno-tree-loop-distribute-patterns -Wall -Wno-misleading-indentation -Wno-unused-function -Isdk/include
LDFLAGS = -Wl,-q -Wl,--no-dynamic-linker -static
# the kernel must fit a 128K Mac: a few hundred bytes smaller this way
KFLAGS  = -fno-jump-tables -fno-inline-small-functions -fno-optimize-sibling-calls
B    = build
APPS = basic bricks cad cad3d hello mines paint sketch web

all: $(B)/minux84.dsk

$(B) $(B)/apps:
	mkdir -p $@

src/font.h src/hexfont.inc: tools/mkfont.py
	python3 tools/mkfont.py src/font.h

$(B)/boot.bin: src/boot.S src/hexfont.inc | $(B)
	$(CC) -m68000 -Isrc -c $< -o $(B)/boot.o
	$(CROSS)ld -Ttext=0 --oformat binary -o $@ $(B)/boot.o

$(B)/kernel.m84: src/start.S src/kernel.c src/font.h src/pfont.h src/icons.h src/logo.h src/link.ld sdk/lib/m84rt.c sdk/include/minux84.h tools/reloc.py | $(B)
	$(CC) $(CFLAGS) $(KFLAGS) -T src/link.ld $(LDFLAGS) src/start.S src/kernel.c sdk/lib/m84rt.c -o $(B)/kernel.elf
	python3 tools/reloc.py $(B)/kernel.elf $@

$(B)/apps/%.m84: sdk/examples/%.c sdk/lib/crt0.S sdk/lib/m84rt.c sdk/lib/app.ld sdk/include/minux84.h tools/reloc.py | $(B)/apps
	$(CC) $(CFLAGS) -T sdk/lib/app.ld $(LDFLAGS) sdk/lib/crt0.S sdk/lib/m84rt.c $< -o $(B)/apps/$*.elf
	python3 tools/reloc.py $(B)/apps/$*.elf $@

$(B)/minux84.dsk: $(B)/boot.bin $(B)/kernel.m84 $(APPS:%=$(B)/apps/%.m84) tools/mkdisk.py $(shell find rootfs -type f)
	python3 tools/mkdisk.py --root rootfs --version $(VERSION) $(B)/boot.bin $(B)/kernel.m84 $(B)/minux84 $(APPS:%=$(B)/apps/%.m84)

# terminal test harness (runs the shell + BASIC on the build machine)
host: src/kernel.c | $(B)
	gcc -DHOST -w -Isdk/include -Isrc src/kernel.c -o $(B)/minux84-host

# release: floppy images + SDK zip in dist/
SDKDIR = $(B)/minux84-sdk-$(VERSION)
release: all
	rm -rf $(SDKDIR) && mkdir -p $(SDKDIR)/bin $(SDKDIR)/tools dist
	cp -r sdk/include sdk/lib sdk/examples sdk/Makefile sdk/README.md rootfs $(SDKDIR)/
	cp $(B)/boot.bin $(B)/kernel.m84 $(SDKDIR)/bin/
	cp tools/mkdisk.py tools/reloc.py tools/m84proxy.py $(SDKDIR)/tools/
	cd $(B) && rm -f ../dist/minux84-sdk-$(VERSION).zip && zip -qr ../dist/minux84-sdk-$(VERSION).zip minux84-sdk-$(VERSION)
	cp $(B)/minux84.dsk dist/minux84-$(VERSION).dsk
	cp $(B)/minux84.image dist/minux84-$(VERSION).image
	cd dist && sha256sum minux84-$(VERSION).dsk minux84-$(VERSION).image minux84-sdk-$(VERSION).zip > SHA256SUMS

clean:
	rm -rf $(B)
.PHONY: all host release clean
