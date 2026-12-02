#!/usr/bin/env python3
"""Write src/font.h from the public-domain 8x8 bitmap font (font8x8_basic,
after Daniel Hepper / IBM PC BIOS). Source rows are LSB = leftmost pixel;
the Mac framebuffer wants MSB = leftmost, so every byte is bit-reversed."""
import sys
F = """
00 00 00 00 00 00 00 00|18 3C 3C 18 18 00 18 00|36 36 00 00 00 00 00 00|36 36 7F 36 7F 36 36 00
0C 3E 03 1E 30 1F 0C 00|00 63 33 18 0C 66 63 00|1C 36 1C 6E 3B 33 6E 00|06 06 03 00 00 00 00 00
18 0C 06 06 06 0C 18 00|06 0C 18 18 18 0C 06 00|00 66 3C FF 3C 66 00 00|00 0C 0C 3F 0C 0C 00 00
00 00 00 00 00 0C 0C 06|00 00 00 3F 00 00 00 00|00 00 00 00 00 0C 0C 00|60 30 18 0C 06 03 01 00
3E 63 73 7B 6F 67 3E 00|0C 0E 0C 0C 0C 0C 3F 00|1E 33 30 1C 06 33 3F 00|1E 33 30 1C 30 33 1E 00
38 3C 36 33 7F 30 78 00|3F 03 1F 30 30 33 1E 00|1C 06 03 1F 33 33 1E 00|3F 33 30 18 0C 0C 0C 00
1E 33 33 1E 33 33 1E 00|1E 33 33 3E 30 18 0E 00|00 0C 0C 00 00 0C 0C 00|00 0C 0C 00 00 0C 0C 06
18 0C 06 03 06 0C 18 00|00 00 3F 00 00 3F 00 00|06 0C 18 30 18 0C 06 00|1E 33 30 18 0C 00 0C 00
3E 63 7B 7B 7B 03 1E 00|0C 1E 33 33 3F 33 33 00|3F 66 66 3E 66 66 3F 00|3C 66 03 03 03 66 3C 00
1F 36 66 66 66 36 1F 00|7F 46 16 1E 16 46 7F 00|7F 46 16 1E 16 06 0F 00|3C 66 03 03 73 66 7C 00
33 33 33 3F 33 33 33 00|1E 0C 0C 0C 0C 0C 1E 00|78 30 30 30 33 33 1E 00|67 66 36 1E 36 66 67 00
0F 06 06 06 46 66 7F 00|63 77 7F 7F 6B 63 63 00|63 67 6F 7B 73 63 63 00|1C 36 63 63 63 36 1C 00
3F 66 66 3E 06 06 0F 00|1E 33 33 33 3B 1E 38 00|3F 66 66 3E 36 66 67 00|1E 33 07 0E 38 33 1E 00
3F 2D 0C 0C 0C 0C 1E 00|33 33 33 33 33 33 3F 00|33 33 33 33 33 1E 0C 00|63 63 63 6B 7F 77 63 00
63 63 36 1C 1C 36 63 00|33 33 33 1E 0C 0C 1E 00|7F 63 31 18 4C 66 7F 00|1E 06 06 06 06 06 1E 00
03 06 0C 18 30 60 40 00|1E 18 18 18 18 18 1E 00|08 1C 36 63 00 00 00 00|00 00 00 00 00 00 00 FF
0C 0C 18 00 00 00 00 00|00 00 1E 30 3E 33 6E 00|07 06 06 3E 66 66 3B 00|00 00 1E 33 03 33 1E 00
38 30 30 3E 33 33 6E 00|00 00 1E 33 3F 03 1E 00|1C 36 06 0F 06 06 0F 00|00 00 6E 33 33 3E 30 1F
07 06 36 6E 66 66 67 00|0C 00 0E 0C 0C 0C 1E 00|30 00 30 30 30 33 33 1E|07 06 66 36 1E 36 67 00
0E 0C 0C 0C 0C 0C 1E 00|00 00 33 7F 7F 6B 63 00|00 00 1F 33 33 33 33 00|00 00 1E 33 33 33 1E 00
00 00 3B 66 66 3E 06 0F|00 00 6E 33 33 3E 30 78|00 00 3B 6E 66 06 0F 00|00 00 3E 03 1E 30 1F 00
08 0C 3E 0C 0C 2C 18 00|00 00 33 33 33 33 6E 00|00 00 33 33 33 1E 0C 00|00 00 63 6B 7F 7F 36 00
00 00 63 36 1C 36 63 00|00 00 33 33 33 3E 30 1F|00 00 3F 19 0C 26 3F 00|38 0C 0C 07 0C 0C 38 00
18 18 18 00 18 18 18 00|07 0C 0C 38 0C 0C 07 00|6E 3B 00 00 00 00 00 00
"""
rev = lambda b: int("{:08b}".format(b)[::-1], 2)
glyphs = [[rev(int(x, 16)) for x in g.split()] for g in F.replace("\n", "|").split("|") if g.strip()]
assert len(glyphs) == 95, len(glyphs)
# char 127: the command-key symbol, for menu shortcuts
glyphs.append([0x44, 0xAA, 0x7C, 0x28, 0x7C, 0xAA, 0x44, 0x00])
out = ["/* 8x8 font, ASCII 32..126 - public domain font8x8_basic (tools/mkfont.py) */",
       "static const unsigned char font8[96][8] = {"]
for i, g in enumerate(glyphs):
    out.append("  {" + ",".join("0x%02X" % r for r in g) + "}, /* %s */" % (repr(chr(32 + i)) if i < 95 else "command key"))
out.append("};")
open(sys.argv[1], "w").write("\n".join(out) + "\n")
# hex digit glyphs for the boot block's crash screen
hexg = [glyphs[ord(c) - 32] for c in "0123456789ABCDEF"]
inc = "/* hex digits 0-F, 8 bytes each (tools/mkfont.py) */\n"
inc += "".join("        .byte " + ",".join("0x%02X" % b for b in g) + "\n" for g in hexg)
open(sys.argv[1].replace("font.h", "hexfont.inc"), "w").write(inc)
