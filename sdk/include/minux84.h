/* minux84.h - Minux84 SDK public API (version 1, 0.3.0-alpha)
 *
 * A Minux84 app is a relocatable 68000 binary (.m84, made by tools/reloc.py).
 * The kernel loads it into a 16 KB area below the screen, relocates it and calls
 *     int main(const m84_api *os, int argc, char **argv);
 * Everything the app can do with the system goes through the `os` table.  */
#ifndef MINUX84_H
#define MINUX84_H

#define M84_MAGIC        0x4D383441UL   /* 'M84A' */
#define M84_API_VERSION  1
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
    /* RAM filesystem */
    int  (*fread)(const char *path, char *buf, int max);       /* -1 = error */
    int  (*fwrite)(const char *path, const char *buf, int len);
    /* misc */
    void (*beep)(void);
    unsigned char *(*screen)(void);       /* raw framebuffer, 64 bytes/row   */
    void (*redraw)(void);                 /* repaint desktop + empty Terminal*/
    int  (*random)(int n);                /* 0 .. n-1                        */
};
typedef struct m84_api m84_api;

#endif
