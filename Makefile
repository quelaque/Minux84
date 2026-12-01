VERSION = 0.1.2-alpha
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 \
          -fno-store-merging -fdisable-tree-bswap -fno-tree-loop-distribute-patterns -Wall -Wno-misleading-indentation -Wno-unused-function -Isdk/include
LDFLAGS = -Wl,-q -Wl,--no-dynamic-linker -static
B    = build
APPS = hello sketch

all: $(B)/linux84.dsk

$(B) $(B)/apps:
	mkdir -p $@

src/font.h src/hexfont.inc: tools/mkfont.py
	python3 tools/mkfont.py src/font.h

$(B)/boot.bin: src/boot.S src/hexfont.inc | $(B)
	$(CC) -m68000 -Isrc -c $< -o $(B)/boot.o
	$(CROSS)ld -Ttext=0 --oformat binary -o $@ $(B)/boot.o

$(B)/kernel.l84: src/start.S src/kernel.c src/font.h src/link.ld sdk/lib/l84rt.c sdk/include/linux84.h tools/reloc.py | $(B)
	$(CC) $(CFLAGS) -T src/link.ld $(LDFLAGS) src/start.S src/kernel.c sdk/lib/l84rt.c -o $(B)/kernel.elf
	python3 tools/reloc.py $(B)/kernel.elf $@

$(B)/apps/%.l84: sdk/examples/%.c sdk/lib/crt0.S sdk/lib/l84rt.c sdk/lib/app.ld sdk/include/linux84.h tools/reloc.py | $(B)/apps
	$(CC) $(CFLAGS) -T sdk/lib/app.ld $(LDFLAGS) sdk/lib/crt0.S sdk/lib/l84rt.c $< -o $(B)/apps/$*.elf
	python3 tools/reloc.py $(B)/apps/$*.elf $@

$(B)/linux84.dsk: $(B)/boot.bin $(B)/kernel.l84 $(APPS:%=$(B)/apps/%.l84) tools/mkdisk.py
	python3 tools/mkdisk.py $(B)/boot.bin $(B)/kernel.l84 $(B)/linux84 $(APPS:%=$(B)/apps/%.l84)

# terminal test harness (runs the shell + BASIC on the build machine)
host: src/kernel.c | $(B)
	gcc -DHOST -w -Isdk/include -Isrc src/kernel.c -o $(B)/linux84-host

# release: floppy images + SDK zip in dist/
SDKDIR = $(B)/linux84-sdk-$(VERSION)
release: all
	rm -rf $(SDKDIR) && mkdir -p $(SDKDIR)/bin $(SDKDIR)/tools dist
	cp -r sdk/include sdk/lib sdk/examples sdk/Makefile sdk/README.md $(SDKDIR)/
	cp $(B)/boot.bin $(B)/kernel.l84 $(SDKDIR)/bin/
	cp tools/mkdisk.py tools/reloc.py $(SDKDIR)/tools/
	cd $(B) && rm -f ../dist/linux84-sdk-$(VERSION).zip && zip -qr ../dist/linux84-sdk-$(VERSION).zip linux84-sdk-$(VERSION)
	cp $(B)/linux84.dsk dist/linux84-$(VERSION).dsk
	cp $(B)/linux84.image dist/linux84-$(VERSION).image
	cd dist && sha256sum linux84-$(VERSION).dsk linux84-$(VERSION).image linux84-sdk-$(VERSION).zip > SHA256SUMS

clean:
	rm -rf $(B)
.PHONY: all host release clean
