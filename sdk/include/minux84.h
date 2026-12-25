/* minux84.h - Minux84 SDK public API (version 3, 0.4.2-alpha)
 *
 * A Minux84 app is a relocatable 68000 binary (.m84, made by tools/reloc.py).
 * The kernel reads it from the floppy into a 16 KB area below the screen,
 * relocates it and calls
 *     int main(const m84_api *os, int argc, char **argv);
 * Everything the app can do with the system goes through the `os` table.
 * Version 2 (0.4) adds the entries after `random`, version 3 (0.4.2) the
 * ones after `ser_get`; check os->version before using them if your app
 * should also run on an older system.                                      */
#ifndef MINUX84_H
#define MINUX84_H

#define M84_MAGIC        0x4D383441UL   /* 'M84A' */
#define M84_API_VERSION  3
#define M84_APP_MAX      0x4000UL       /* 16 KB max (code + data + bss)   */

#define M84_SCREEN_W     512
#define M84_SCREEN_H     342
/* content area of the Terminal window (pixels) */
#define M84_WIN_X0       32
#define M84_WIN_Y0       54
#define M84_WIN_X1       416
#define M84_WIN_Y1       288

/* fill patterns */
#define M84_WHITE        0
#define M84_BLACK        1
#define M84_GRAY         2
#define M84_LTGRAY       3

/* key codes returned by getkey/pollkey */
#define M84_KEY_RETURN   13
#define M84_KEY_BACKSPACE 8
#define M84_CMD          0x100          /* pollkey2: the Command key was down */
#define M84_SHIFT        1              /* mods() */
#define M84_COMMAND      2
#define M84_OPTION       4
#define M84_CAPSLOCK     8

/* fonts for text2/textwidth */
#define M84_FONT_SYSTEM  0              /* bold, 13 rows (menus, dialogs)  */
#define M84_FONT_SMALL   1              /* 10 rows (icon names, lists)     */
#define M84_FONT_MONO    2              /* the Terminal's 8x8 font         */

struct m84_api {
    unsigned long  magic;                 /* M84_MAGIC                       */
    unsigned short version;               /* M84_API_VERSION                 */
    unsigned short reserved;
    /* terminal */
    void (*putc)(char c);
    void (*puts)(const char *s);
    void (*putn)(int n);
    int  (*getline)(char *buf, int max);  /* blocking line editor           */
    int  (*getkey)(void);                 /* blocking, returns char         */
    int  (*pollkey)(void);                /* -1 if no key waiting           */
    void (*clear)(void);                  /* clear Terminal window          */
    /* graphics (1-bit, 512x342, x1/y1 exclusive) */
    void (*fill)(int x0, int y0, int x1, int y1, int pattern);
    void (*invert)(int x0, int y0, int x1, int y1);
    void (*frame)(int x0, int y0, int x1, int y1);
    void (*text)(int col, int y, const char *s); /* col = x/8 (8x8 font)    */
    /* input / time */
    unsigned long (*ticks)(void);         /* 1/60 s since boot               */
    void (*mouse)(int *x, int *y);
    int  (*button)(void);                 /* 1 while mouse button is down    */
    /* files (in memory; sync writes them to the floppy) */
    int  (*fread)(const char *path, char *buf, int max);       /* -1 = error */
    int  (*fwrite)(const char *path, const char *buf, int len); /* -1 = full */
    /* misc */
    void (*beep)(void);
    unsigned char *(*screen)(void);       /* raw framebuffer, 64 bytes/row   */
    void (*redraw)(void);                 /* repaint desktop + empty Terminal*/
    int  (*random)(int n);                /* 0 .. n-1                        */
    /* ---- version 2 ---- */
    int  (*pollkey2)(void);               /* -1, or key | M84_CMD if Command */
    int  (*brk)(void);                    /* 1 if Command-period was typed;
                                             other keys wait for getline    */
    int  (*text2)(int x, int y, const char *s, int font, int white);
                                          /* y = top of the text; returns the
                                             x after it; white = white ink  */
    int  (*textwidth)(const char *s, int font);
    int  (*alert)(const char *line1, const char *line2, int cancel);
                                          /* OK (and Cancel): 1 = OK        */
    int  (*ask)(const char *prompt, char *buf, int max);
                                          /* a dialog with a text field; buf
                                             holds the default; 1 = OK      */
    int  (*sync)(void);                   /* write the files to the floppy:
                                             0, or the disk error (-44 =
                                             locked)                        */
    int  (*fread_at)(const char *path, long offset, char *buf, int max);
    int  (*fappend)(const char *path, const char *buf, int len);
    int  (*shell)(const char *command);   /* run a shell command (not an app)*/
    void (*busy)(int on);                 /* the hourglass pointer          */
    void (*menubar)(const char *const *titles, const char *const *const *items);
                                          /* the app's own menus: titles and
                                             each item list end with 0; an
                                             item "(Cut|X" is disabled with
                                             Command-X, "!Grid" checked, "-"
                                             a line. Drawn at once.         */
    int  (*menuselect)(int x, int y);     /* a click at x,y in the menu bar:
                                             pulls the menu down; returns
                                             menu*256 + item, or -1         */
    /* the modem port, polled (no interrupts: read it often, or use flow
       control; the SCC keeps only 3 bytes)                                */
    void (*ser_open)(long baud);          /* 9600, 19200 or 57600, 8N1      */
    void (*ser_put)(int c);
    int  (*ser_get)(void);                /* -1 if nothing came             */
    /* ---- version 3 ---- */
    void (*sound)(int hz, int ticks);     /* a square wave at the volume of the
                                             Control Panel; returns after
                                             `ticks` 60ths of a second (also
                                             at volume 0, in silence)        */
    void (*cursor)(int show);             /* hide the pointer (games), show it */
    int  (*mods)(void);                   /* keys held now: M84_SHIFT ...    */
};
typedef struct m84_api m84_api;

#endif
