/* sketch - draw in the Terminal window with the mouse; any key quits */
#include <linux84.h>

int main(const l84_api *os, int argc, char **argv)
{
    int x, y;
    os->fill(L84_WIN_X0, L84_WIN_Y0, L84_WIN_X1, L84_WIN_Y1, L84_WHITE);
    os->text(L84_WIN_X0 / 8, L84_WIN_Y0 + 2, "Sketch: drag to draw, any key quits");
    os->fill(L84_WIN_X0, L84_WIN_Y0 + 12, L84_WIN_X1, L84_WIN_Y0 + 13, L84_GRAY);
    for (;;) {
        if (os->pollkey() >= 0) break;
        os->mouse(&x, &y);
        if (os->button() && x >= L84_WIN_X0 && x < L84_WIN_X1 - 2 &&
            y >= L84_WIN_Y0 + 14 && y < L84_WIN_Y1 - 2)
            os->fill(x, y, x + 2, y + 2, L84_BLACK);
    }
    os->clear();
    os->puts("Sketch closed.\n");
    return 0;
}
