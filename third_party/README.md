# Third-party files

`helvB12-ISO8859-1.pcf.gz` and `helvR10-ISO8859-1.pcf.gz` are two of the
X11 75 dpi bitmap fonts (Debian/Ubuntu package `xfonts-75dpi`).
`tools/mkpfont.py` turns them into `src/pfont.h`, the system font and the
small font of the Minux84 desktop. Their notice:

    Copyright 1984-1989, 1994 Adobe Systems Incorporated.
    Copyright 1988, 1994 Digital Equipment Corporation.

    Adobe is a trademark of Adobe Systems Incorporated which may be
    registered in certain jurisdictions.
    Permission to use these trademarks is hereby granted only in
    association with the images described in this file.

    Permission to use, copy, modify, distribute and sell this software
    and its documentation for any purpose and without fee is hereby
    granted, provided that the above copyright notices appear in all
    copies and that both those copyright notices and this permission
    notice appear in supporting documentation, and that the names of
    Adobe Systems and Digital Equipment Corporation not be used in
    advertising or publicity pertaining to distribution of the software
    without specific, written prior permission.  Adobe Systems and
    Digital Equipment Corporation make no representations about the
    suitability of this software for any purpose.  It is provided "as
    is" without express or implied warranty.

The 8x8 Terminal font (`src/font.h`, from `font8x8_basic`) is in the public
domain.
