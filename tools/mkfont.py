#!/usr/bin/env python3
# 8x8 bitmap font generator (ASCII 32..126) -> src/font.h
import sys
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 9)
out = ["/* auto-generated 8x8 font, ASCII 32..126 */", "static const unsigned char font8[95][8] = {"]
for c in range(32, 127):
    im = Image.new("L", (8, 8), 0)
    ImageDraw.Draw(im).text((1, -2), chr(c), font=f, fill=255)
    rows = []
    for y in range(8):
        b = 0
        for x in range(8):
            if im.getpixel((x, y)) > 110: b |= 0x80 >> x
        rows.append(b)
    out.append("  {" + ",".join("0x%02X" % r for r in rows) + "}, /* %r */" % chr(c))
out.append("};")
open(sys.argv[1], "w").write("\n".join(out) + "\n")
