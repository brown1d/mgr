#pragma once
#include <stdio.h>
#include <stdint.h>
typedef struct MovieBitmap BITMAP;
#define OPCODE(c) ((c) & 15)

static inline int bit_size(int w, int h, int depth) {
    if (w <= 0 || w > 4096 || h <= 0 || h > 4096 || depth != 1)
        return 0;
    return ((w + 31) / 32) * 4 * h;
}
