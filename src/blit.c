// C17 port of Bellcore newport1/blit.C. See COPYRIGHT.
#include "color.h"
#include <stdlib.h>
#define BLIT_ONLY
#include "original.h"
Bitmap *bitmap(int w, int h) { return bitmap_depth(w, h, 1); }
Bitmap *bitmap_depth(int w, int h, int depth) {
#ifdef MGR_COLOR
    if (depth != 1 && depth != 8)
        return NULL;
#else
    if (depth != 1)
        return NULL;
#endif
    if (w < 1 || h < 1 || w > 2048 || h > 2048)
        return NULL;
    int stride = (w * depth + 31) / 32;
    Bitmap *m = calloc(1, sizeof(*m) + sizeof(uint32_t) * stride * h);
    if (m) {
        m->depth = depth;
        m->wide = w;
        m->high = h;
        m->stride = stride;
    }
    return m;
}
static uint32_t word(const Bitmap *m, int col, int y) {
    return col < 0 || col >= m->stride ? 0 : m->data[y * m->stride + col];
}
uint8_t bitmap_value(const Bitmap *m, int x, int y) {
    if (!m || (unsigned)x >= (unsigned)m->wide || (unsigned)y >= (unsigned)m->high)
        return 0;
    int pos = x * m->depth;
    return (m->data[y * m->stride + pos / 32] >> (32 - m->depth - pos % 32)) &
           ((1u << m->depth) - 1);
}
void bitmap_put(Bitmap *m, int x, int y, uint8_t value) {
    if (!m || (unsigned)x >= (unsigned)m->wide || (unsigned)y >= (unsigned)m->high)
        return;
    int pos = x * m->depth, shift = 32 - m->depth - pos % 32;
    uint32_t *d = m->data + y * m->stride + pos / 32, mask = ((1u << m->depth) - 1) << shift;
    *d = (*d & ~mask) | (((uint32_t)value << shift) & mask);
}
bool pixel(const Bitmap *m, int x, int y) { return bitmap_value(m, x, y) != 0; }
void point(Bitmap *m, int x, int y, int op) {
    if (!m || (unsigned)x >= (unsigned)m->wide || (unsigned)y >= (unsigned)m->high)
        return;
#ifdef MGR_COLOR
    if (m->depth == 8) {
        color_blit(m, x, y, 1, 1, op, NULL, 0, 0);
        return;
    }
#endif
    uint32_t *d = m->data + y * m->stride + x / 32, mask = UINT32_C(0x80000000) >> (x % 32);
    *d = (*d & ~mask) | (raster(op, *d, UINT32_MAX) & mask);
}
// Original clipping and opcode expressions are compiled from the archive.
// Use 64-bit temporaries for the clipper and sequence each word access explicitly.
// The 1989 macros incremented dst and dereferenced it in the same assignment.
void bit_blit(Bitmap *dst_map, int dx, int dy, int w, int h, int op, const Bitmap *src_map,
              int sx, int sy) {
    if (!dst_map)
        return;
    int64_t x_dst = dx, y_dst = dy, wide = w, count = h, x_src = sx, y_src = sy, i;
    uint32_t lmask, rmask;
#define GETLSB(word, shift) ((word) >> (shift))
#define GETMSB(word, shift) ((word) << (shift))
#include "clip.inc"
#undef GETLSB
#undef GETMSB
#ifdef MGR_COLOR
    if (dst_map->depth == 8 || (src_map && src_map->depth == 8)) {
        color_blit(dst_map, x_dst, y_dst, wide, count, op, src_map, x_src, y_src);
        return;
    }
#endif
    int first = x_dst / 32, last = (x_dst + wide - 1) / 32;
    bool up = src_map == dst_map && y_dst > y_src, left = src_map == dst_map && x_dst > x_src;
    for (int row = 0; row < count; row++) {
        int y = up ? count - 1 - row : row;
        for (int k = 0; k <= last - first; k++) {
            int col = left ? last - k : first + k;
            uint32_t mask =
                (col == first ? lmask : UINT32_MAX) & (col == last ? rmask : UINT32_MAX);
            uint32_t s = UINT32_MAX;
            if (src_map) {
                int pos = x_src + col * 32 - x_dst;
                int offset = (pos + 32) % 32, index = (pos - offset) / 32;
                s = word(src_map, index, y_src + y) << offset;
                if (offset)
                    s |= word(src_map, index + 1, y_src + y) >> (32 - offset);
            }
            uint32_t *d = dst_map->data + (y_dst + y) * dst_map->stride + col;
            *d = (*d & ~mask) | (raster(op, *d, s) & mask);
        }
    }
}
void line(Bitmap *m, int x, int y, int u, int v, int op) {
    if (!m)
        return;
    // Clip large terminal coordinates before stepping the Bresenham line.
    for (;;) {
        int a = (x < 0) | ((x >= m->wide) << 1) | ((y < 0) << 2) | ((y >= m->high) << 3);
        int b = (u < 0) | ((u >= m->wide) << 1) | ((v < 0) << 2) | ((v >= m->high) << 3);
        if (a & b)
            return;
        if (!(a | b))
            break;
        int c = a ? a : b, xx, yy;
        if (c & 12) {
            yy = c & 4 ? 0 : m->high - 1;
            xx = x + (int64_t)(u - x) * (yy - y) / (v - y);
        } else {
            xx = c & 1 ? 0 : m->wide - 1;
            yy = y + (int64_t)(v - y) * (xx - x) / (u - x);
        }
        if (a) {
            x = xx;
            y = yy;
        } else {
            u = xx;
            v = yy;
        }
    }
    int dx = abs(u - x), dy = -abs(v - y), err = dx + dy;
    for (;;) {
        point(m, x, y, op);
        if (x == u && y == v)
            break;
        int twice = 2 * err;
        if (twice >= dy) {
            err += dy;
            x += x < u ? 1 : -1;
        }
        if (twice <= dx) {
            err += dx;
            y += y < v ? 1 : -1;
        }
    }
}
void circle(Bitmap *m, int x, int y, int r, int op) {
    if (!m || r < 0 || r > 4096)
        return;
    if (!r) {
        point(m, x, y, op);
        return;
    }
    for (int a = r, b = 0, err = 1 - r; a >= b; b++) {
        for (int i = -1; i <= 1; i += 2)
            for (int j = -1; j <= 1; j += 2) {
                if (b || j == 1)
                    point(m, x + i * a, y + j * b, op);
                if (a != b && (b || i == 1))
                    point(m, x + i * b, y + j * a, op);
            }
        if (err < 0)
            err += 2 * b + 3;
        else {
            err += 2 * (b - a) + 5;
            a--;
        }
    }
}
