VERSION = 0.1.0-alpha
CROSS  ?= m68k-linux-gnu-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
CFLAGS  = -m68000 -Os -ffreestanding -fno-builtin -nostdlib -fno-pic -fomit-frame-pointer \
          --param=min-pagesize=0 -Wall -Wno-misleading-indentation -Wno-unused-function -Isdk/include
LDFLAGS = -Wl,--no-dynamic-linker -static
B    = build
APPS = hello sketch

all: $(B)/linux84.dsk

$(B) $(B)/apps:
	mkdir -p $@

src/font.h: tools/mkfont.py
	python3 tools/mkfont.py $@

$(B)/boot.bin: src/boot.S | $(B)
	$(CC) -m68000 -c $< -o $(B)/boot.o
	$(OBJCOPY) -O binary -j .text $(B)/boot.o $@

$(B)/kernel.bin: src/start.S src/kernel.c src/font.h src/link.ld sdk/lib/l84rt.c sdk/include/linux84.h | $(B)
	$(CC) $(CFLAGS) -T src/link.ld $(LDFLAGS) src/start.S src/kernel.c sdk/lib/l84rt.c -o $(B)/kernel.elf
	$(OBJCOPY) -O binary $(B)/kernel.elf $@

$(B)/apps/%.bin: sdk/examples/%.c sdk/lib/crt0.S sdk/lib/l84rt.c sdk/lib/app.ld sdk/include/linux84.h | $(B)/apps
	$(CC) $(CFLAGS) -T sdk/lib/app.ld $(LDFLAGS) sdk/lib/crt0.S sdk/lib/l84rt.c $< -o $(B)/apps/$*.elf
	$(OBJCOPY) -O binary $(B)/apps/$*.elf $@

$(B)/linux84.dsk: $(B)/boot.bin $(B)/kernel.bin $(APPS:%=$(B)/apps/%.bin) tools/mkdisk.py
	python3 tools/mkdisk.py $(B)/boot.bin $(B)/kernel.bin $(B)/linux84 $(APPS:%=$(B)/apps/%.bin)

# terminal test harness (runs the shell + BASIC on the build machine)
host: src/kernel.c | $(B)
	gcc -DHOST -w -Isdk/include -Isrc src/kernel.c -o $(B)/linux84-host

# release: floppy images + SDK zip in dist/
SDKDIR = $(B)/linux84-sdk-$(VERSION)
release: all
	rm -rf $(SDKDIR) && mkdir -p $(SDKDIR)/bin $(SDKDIR)/tools dist
	cp -r sdk/include sdk/lib sdk/examples sdk/Makefile sdk/README.md $(SDKDIR)/
	cp $(B)/boot.bin $(B)/kernel.bin $(SDKDIR)/bin/
	cp tools/mkdisk.py $(SDKDIR)/tools/
	cd $(B) && rm -f ../dist/linux84-sdk-$(VERSION).zip && zip -qr ../dist/linux84-sdk-$(VERSION).zip linux84-sdk-$(VERSION)
	cp $(B)/linux84.dsk dist/linux84-$(VERSION).dsk
	cp $(B)/linux84.image dist/linux84-$(VERSION).image
	cd dist && sha256sum linux84-$(VERSION).dsk linux84-$(VERSION).image linux84-sdk-$(VERSION).zip > SHA256SUMS

clean:
	rm -rf $(B)
.PHONY: all host release clean
