#!/usr/bin/env python3
"""Draw the 32x32 Finder icons with a few primitives and write src/icons.h.
Black pixels are drawn; the system fills white inside each row's outline."""
import sys

def canvas():
    return [[0] * 32 for _ in range(32)]
def rect(c, x0, y0, x1, y1):                     # inclusive
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1): c[y][x] = 1
def frame(c, x0, y0, x1, y1):
    rect(c, x0, y0, x1, y0); rect(c, x0, y1, x1, y1); rect(c, x0, y0, x0, y1); rect(c, x1, y0, x1, y1)

def folder():
    c = canvas()
    rect(c, 2, 5, 11, 5); rect(c, 2, 5, 2, 8)                                   # tab
    for i in range(4): c[5 + i][11 + i] = 1
    frame(c, 1, 8, 30, 28); rect(c, 2, 29, 31, 29); rect(c, 31, 9, 31, 29)        # body + shadow
    return c
def document(lines=True):
    c = canvas()
    rect(c, 5, 1, 19, 1); rect(c, 5, 1, 5, 30); rect(c, 5, 30, 26, 30); rect(c, 26, 8, 26, 30)  # page
    for i in range(7): c[1 + i][19 + i] = 1                                                  # cut corner
    rect(c, 19, 1, 19, 8); rect(c, 19, 8, 26, 8)                                             # fold
    if lines:
        for y, w in ((12, 16), (15, 16), (18, 12), (21, 16), (24, 9)): rect(c, 9, y, 9 + w - 1, y)
    return c
def basicdoc():
    c = document(False)
    # "10" and a line of program text
    for y, row in enumerate(["..#..###.", ".##..#.#.", "..#..#.#.", "..#..#.#.", ".###.###."]):
        for x, ch in enumerate(row):
            if ch == "#": c[12 + y][8 + x] = 1
    rect(c, 18, 14, 23, 14); rect(c, 9, 20, 23, 20); rect(c, 9, 23, 19, 23)
    return c
def disk():
    c = canvas()
    frame(c, 2, 1, 29, 30); c[1][28] = c[1][29] = c[2][29] = 0; c[2][28] = 1   # corner cut
    rect(c, 9, 1, 22, 11); rect(c, 17, 3, 20, 9)
    for y in range(3, 10): c[y][17] = c[y][18] = c[y][19] = c[y][20] = 0
    frame(c, 7, 16, 24, 30); rect(c, 10, 20, 21, 20); rect(c, 10, 24, 21, 24)
    return c
def trash(full):
    c = canvas()
    if full:                                                                  # paper sticking out
        frame(c, 8, 0, 14, 5); frame(c, 17, 1, 23, 5); rect(c, 10, 2, 12, 2); rect(c, 19, 3, 21, 3)
    else:
        rect(c, 12, 1, 19, 1); rect(c, 12, 1, 12, 3); rect(c, 19, 1, 19, 3)    # handle
    frame(c, 3, 3 + 2 * full, 28, 7 + 2 * full)                               # lid (lifted when full)
    frame(c, 5, 8 + 2 * full, 26, 30)                                         # can
    for x in range(9, 24, 4): rect(c, x, 11 + 2 * full, x, 27)
    return c
def words(c):
    return [int("".join(str(v) for v in row), 2) for row in c]

icons = {"ic_folder": folder(), "ic_doc": document(), "ic_basdoc": basicdoc(),
         "ic_disk": disk(), "ic_trash": trash(False), "ic_trashfull": trash(True)}
out = ["/* Finder icons, 32x32, MSB = left (tools/mkicons.py) */"]
for name, c in icons.items():
    out.append("static const u32 %s[32]={%s};" % (name, ",".join("0x%08XUL" % w for w in words(c))))
open(sys.argv[1], "w").write("\n".join(out) + "\n")
if len(sys.argv) > 2:                               # preview sheet
    from PIL import Image
    im = Image.new("L", (len(icons) * 40, 36), 255)
    for i, c in enumerate(icons.values()):
        for y in range(32):
            for x in range(32):
                if c[y][x]: im.putpixel((i * 40 + 2 + x, 2 + y), 0)
    im.resize((im.width * 4, im.height * 4), Image.NEAREST).save(sys.argv[2])
