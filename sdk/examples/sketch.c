/* sketch - draw in the Terminal window with the mouse; any key quits */
#include <minux84.h>

int main(const m84_api *os, int argc, char **argv)
{
    int x, y;
    os->fill(M84_WIN_X0, M84_WIN_Y0, M84_WIN_X1, M84_WIN_Y1, M84_WHITE);
    os->text(M84_WIN_X0 / 8, M84_WIN_Y0 + 2, "Sketch: drag to draw, any key quits");
    os->fill(M84_WIN_X0, M84_WIN_Y0 + 12, M84_WIN_X1, M84_WIN_Y0 + 13, M84_GRAY);
    for (;;) {
        if (os->pollkey() >= 0) break;
        os->mouse(&x, &y);
        if (os->button() && x >= M84_WIN_X0 && x < M84_WIN_X1 - 2 &&
            y >= M84_WIN_Y0 + 14 && y < M84_WIN_Y1 - 2)
            os->fill(x, y, x + 2, y + 2, M84_BLACK);
    }
    os->clear();
    os->puts("Sketch closed.\n");
    return 0;
}
