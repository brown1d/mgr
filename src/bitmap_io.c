#include "blit.h"
#include <stdlib.h>

// Bellcore bitmap(5), MSB first, with byte, 16-bit or 32-bit row padding.
Bitmap *bitmap_read(FILE *in) {
    unsigned char header[8];
    if (fread(header, 1, 6, in) != 6 || header[1] != 'z')
        return NULL;
    int alignment, depth = 1;
    switch (header[0]) {
    case 'y':
        if (fread(header + 6, 1, 2, in) != 2)
            return NULL;
        depth = header[6] - 32;
        alignment = 8;
        break;
    case 'z':
        alignment = 16;
        break;
    case 'x':
        alignment = 32;
        break;
    default:
        return NULL;
    }
    for (int i = 2; i < 6; i++)
        if (header[i] < 32 || header[i] > 95)
            return NULL;
    int w = (header[2] - 32) * 64 + header[3] - 32;
    int h = (header[4] - 32) * 64 + header[5] - 32;
    Bitmap *m = bitmap_depth(w, h, depth);
    if (!m)
        return NULL;
    int bytes = ((w * depth + alignment - 1) / alignment) * (alignment / 8);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < bytes; x++) {
            int c = getc(in);
            if (c == EOF) {
                free(m);
                return NULL;
            }
            m->data[y * m->stride + x / 4] |= (uint32_t)c << (24 - 8 * (x % 4));
        }
    return m;
}

bool bitmap_write(FILE *out, const Bitmap *m) {
    int w = m->wide, h = m->high;
    unsigned char header[] = {'y',         'z',         32 + w / 64,   32 + w % 64,
                              32 + h / 64, 32 + h % 64, 32 + m->depth, 32};
    if (fwrite(header, 1, 8, out) != 8)
        return false;
    w *= m->depth;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x += 8) {
            unsigned byte = m->data[y * m->stride + x / 32] >> (24 - x % 32);
            if (x + 8 > w)
                byte &= 255u << (x + 8 - w);
            if (putc(byte & 255, out) == EOF)
                return false;
        }
    return !ferror(out);
}
