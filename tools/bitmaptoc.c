#include "blit.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fputs("usage: bitmaptoc file ...\n", stderr);
        return 2;
    }
    puts("#include <stdint.h>");
    for (int i = 1; i < argc; i++) {
        FILE *in = fopen(argv[i], "rb");
        if (!in) {
            perror(argv[i]);
            return 1;
        }
        Bitmap *m = bitmap_read(in);
        fclose(in);
        if (!m)
            return 1;
        const char *base = strrchr(argv[i], '/');
        base = base ? base + 1 : argv[i];
        char name[256];
        size_t n = 0;
        while (base[n] && n < sizeof(name) - 1) {
            name[n] = isalnum((unsigned char)base[n]) ? base[n] : '_';
            n++;
        }
        name[n] = 0;
        printf("enum { mgr_%s_width = %d, mgr_%s_height = %d };\n", name, m->wide, name,
               m->high);
        printf("static const uint32_t mgr_%s_data[] = {\n", name);
        for (int j = 0; j < m->high * m->stride; j++)
            printf("0x%08x,%c", (unsigned)m->data[j], (j + 1) % m->stride ? ' ' : '\n');
        puts("};");
        free(m);
    }
    return !!fflush(stdout);
}
