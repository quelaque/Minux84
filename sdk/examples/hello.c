/* hello - the smallest interactive Linux84 app */
#include <linux84.h>

int main(const l84_api *os, int argc, char **argv)
{
    char name[32];
    int i;
    os->puts("Hello from a Linux84 SDK app!\n");
    os->puts("argv:");
    for (i = 0; i < argc; i++) { os->putc(' '); os->puts(argv[i]); }
    os->putc('\n');
    os->puts("What is your name? ");
    os->getline(name, sizeof name);
    os->puts("Nice to meet you, ");
    os->puts(name);
    os->puts("!\n");
    os->fwrite("/tmp/hello.txt", name, 0);   /* create an empty file */
    return 0;
}
