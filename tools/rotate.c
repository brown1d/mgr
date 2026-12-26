#include "blit.h"
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    bool reverse = argc == 2 && !strcmp(argv[1], "-r");
    if (argc != 1 && !reverse) {
        fputs("usage: rotate [-r] < input.mgr > output.mgr\n", stderr);
        return 2;
    }
    Bitmap *src = bitmap_read(stdin);
    if (!src) {
        fputs("rotate: expected a one-bit MGR bitmap\n", stderr);
        return 1;
    }
    Bitmap *dst = bitmap(src->high, src->wide);
    if (!dst) {
        free(src);
        return 1;
    }
    for (int y = 0; y < src->high; y++)
        for (int x = 0; x < src->wide; x++)
            if (pixel(src, x, y) != reverse)
                point(dst, src->high - 1 - y, x, 15);
    bool ok = bitmap_write(stdout, dst) && !fflush(stdout);
    free(src);
    free(dst);
    return !ok;
}
