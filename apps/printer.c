// Raster encoders for the three Bellcore Misc printer filters.
#include "blit.h"
#include <stdlib.h>
#include <string.h>
static void epson(const Bitmap *m) {
    printf("\0343%c\n\n\n", 50);
    for (int y = 0; y < m->high; y += 8) {
        printf("\033*\006%c%c", m->wide & 255, m->wide >> 8);
        for (int x = 0; x < m->wide; x++) {
            unsigned byte = 0;
            for (int i = 0; i < 8; i++)
                if (pixel(m, x, y + i))
                    byte |= 128 >> i;
            putchar(byte);
        }
        putchar('\n');
    }
    printf("\014\033@");
}
int main(int argc, char **argv) {
    const char *name = strrchr(argv[0], '/');
    name = name ? name + 1 : argv[0];
    bool hp = !strcmp(name, "hp_raster");
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "-r")))
        return 2;
    Bitmap *m = bitmap_read(stdin);
    if (!m)
        return 1;
    if (argc == 2)
        bit_blit(m, 0, 0, m->wide, m->high, 5, NULL, 0, 0);
    if (!strcmp(name, "epsfilter"))
        epson(m);
    else {
        int stride = (m->wide + 7) / 8;
        if (hp)
            printf("\033E\033*t300R\033*r1A");
        else {
            int scale = m->wide > 1275 || m->high > 1725 ? 1 : 2;
            printf("\r^PY^-\r^PY^,^IJ%05d^IT%05d^IP0%d0%d^P%04d", (3450 - m->high * scale) / 2,
                   (2550 - m->wide * scale) / 2, scale, scale, stride * 8);
        }
        for (int y = 0; y < m->high; y++) {
            if (hp)
                printf("\033*b%dW", stride);
            for (int x = 0; x < stride; x++) {
                int byte = 0;
                for (int i = 0; i < 8; i++)
                    if (pixel(m, x * 8 + i, y))
                        byte |= 128 >> i;
                if (hp)
                    putchar(byte);
                else
                    printf("%02X", byte);
            }
        }
        fputs(hp ? "\033*rB\014\033E" : "^G^,\r^PY^-\r", stdout);
    }
    free(m);
    return fflush(stdout) || ferror(stdout);
}
