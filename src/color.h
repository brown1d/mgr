#pragma once
#include "blit.h"
// Low four bits select the Boolean raster op. A tag distinguishes an
// explicit black-on-black operation from an unadorned monochrome opcode.
static inline int indexed_op(int op, uint8_t fg, uint8_t bg) {
    return (op & 15) | 0x100000 | (fg << 4) | (bg << 12);
}
void color_blit(Bitmap *, int, int, int, int, int, const Bitmap *, int, int);
void color_palette(uint32_t rgb[256]);
