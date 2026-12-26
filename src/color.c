// Indexed rasters use 4 pixels per word, most significant byte first.
// See Bellcore colorport/Semantics for the six source/destination cases.
#include "color.h"
#define BLIT_ONLY
#include "original.h"

void color_palette(uint32_t rgb[256]) {
    static const uint32_t base[] = {0xffffff, 0,        0xff0000, 0x00ff00,
                                    0x0000ff, 0xffff00, 0x00ffff, 0xff00ff};
    for (int i = 0; i < 256; i++) {
        unsigned r = (i >> 5) * 255 / 7, g = ((i >> 2) & 7) * 255 / 7, b = (i & 3) * 85;
        rgb[i] = (r << 16) | (g << 8) | b;
    }
    for (int i = 0; i < 8; i++) {
        rgb[i] = base[i];
        rgb[i + 8] = (base[i] & 0xfefefe) >> 1;
        rgb[i + 16] = rgb[i + 8] + 0x808080;
    }
    for (int i = 0; i < 24; i++)
        rgb[255 - i] = 0xffffff ^ rgb[i];
}

// Called after the shared clipper. Walk towards the source in overlapping copies.
void color_blit(Bitmap *dst, int dx, int dy, int w, int h, int op, const Bitmap *src, int sx,
                int sy) {
    unsigned fg = (op & 0x100000) ? (op >> 4) & 255 : 1, bg = (op >> 12) & 255;
    bool up = dst == src && dy > sy, left = dst == src && dx > sx;
    for (int j = 0; j < h; j++) {
        int y = up ? h - j - 1 : j;
        for (int i = 0; i < w; i++) {
            int x = left ? w - i - 1 : i;
            unsigned d = bitmap_value(dst, dx + x, dy + y);
            unsigned s = src ? bitmap_value(src, sx + x, sy + y) : fg;
            if (dst->depth == 1)
                s = s != bg;
            else if (src && src->depth == 1)
                s = s ? fg : bg;
            unsigned result = raster(op, d, s);
            if (dst->depth == 8 && !src) {
                if ((op & 15) == 15)
                    result = fg;
                if (!(op & 15))
                    result = bg;
            }
            bitmap_put(dst, dx + x, dy + y, result);
        }
    }
}
