#include "mgr.h"
#include "original.h"
#include <string.h>

#include "faces.inc"

const Face *find_face(const char *path) {
    const char *base = strrchr(path, '/');
    const char *name = base ? base + 1 : path;
    for (size_t i = 0; i < SDL_arraysize(catalog); i++)
        if (!strcmp(name, catalog[i].name))
            return &catalog[i];
    return NULL;
}

static uint8_t bits[HEIGHT][WIDTH / 8];
static uint32_t argb[HEIGHT][WIDTH];
bool inside(Pane *p, int x, int y) { return mousein(x, y, p, 1); }
bool raster_test(void) {
    for (int op = 0; op < 16; op++)
        for (int d = 0; d < 2; d++)
            for (int s = 0; s < 2; s++)
                if ((raster(op, d, s) & 1) != ((op >> (2 * s + d)) & 1))
                    return false;
    return true;
}
static unsigned char plane[HEIGHT][WIDTH];
static void rect(int x, int y, int w, int h, int black) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) {
            plane[j][i] = 0;
            uint8_t mask = 128u >> (i % 8);
            if (black)
                bits[j][i / 8] |= mask;
            else
                bits[j][i / 8] &= ~mask;
        }
}
void stamp(const Face *face, Bitmap *m, int col, int row, unsigned char c, bool reverse) {
    if (!m || c < 32 || c > 126)
        return;
    int shift = 24 - (col % 4) * 8;
    for (int j = 0; j < 16; j++) {
        uint32_t *dst = m->data + (row * 16 + j) * m->stride + col / 4;
        uint32_t byte =
            (face ? face->pixels : font)[j * 96 + (unsigned)(c - 32)] ^ (reverse ? 255 : 0);
        *dst = (*dst & ~(255u << shift)) | (byte << shift);
    }
}
void stamp_op(const Face *face, Bitmap *m, int x, int y, unsigned char c, int op) {
    if (c < 32 || c > 126)
        return;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 8; i++)
            if ((face ? face->pixels : font)[j * 96 + (unsigned)(c - 32)] & (128 >> i))
                point(m, x + i, y + j, op);
}
static void glyph(int x, int y, unsigned char c, bool inv) {
    if (c < 32 || c > 126)
        c = ' ';
    for (int j = 0; j < 16; j++) {
        uint8_t row = raster(inv ? 3 : 12, 0, font[j * 96 + (unsigned)(c - 32)]);
        int shift = x % 8;
        uint8_t *b = &bits[y + j][x / 8];
        b[0] = (b[0] & ~(255u >> shift)) | (row >> shift);
        if (shift)
            b[1] = (b[1] & (255u >> shift)) | (row << (8 - shift));
    }
}
static void label(int x, int y, const char *s, bool inv) {
    for (; *s; s++, x += 8)
        glyph(x, y, *s, inv);
}
static void invert(int, int);

static void pane(Desktop *d, int index) {
    Pane *p = &d->p[index];
    bool active = index == 0;
    bool fat = active && (d->menu == ACTIVE || (!d->menu && !d->mode));
    // border.c: the outside band uses both-1 for focus, outborderwid otherwise.
    int band = fat ? BORDER - 1 : BORDER / 2;
    rect(p->x, p->y, pw(p), ph(p), 1);
    rect(p->x + band, p->y + band, pw(p) - 2 * band, ph(p) - 2 * band, 0);

    Bitmap *m = p->maps[0];
    if (!m)
        return;
    int ox = p->x + BORDER, oy = p->y + BORDER;

    for (int y = 0; y < m->high; y++)
        for (int x = 0; x < m->wide; x++) {
            uint8_t c = bitmap_value(m, x, y);
            plane[oy + y][ox + x] = c;
            if ((c != 0) != p->state.inverse)
                bits[oy + y][(ox + x) / 8] |= 128u >> ((ox + x) % 8);
        }
    if (!active)
        return;
    for (int i = 0; i < p->cols * p->rows; i++) {
        bool selected = i >= SDL_min(d->first, d->last) && i <= SDL_max(d->first, d->last);
        bool cursor = !d->mode && !d->menu && primary(p)->fd >= 0 && !p->hide_cursor &&
                      p->state.cursor != 9 &&
                      i == p->row * p->cols + SDL_min(p->col, p->cols - 1);
        if (!selected && !cursor)
            continue;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 8; x++) {
                int shape = p->state.cursor;
                bool visible = shape == 0 || (shape == 1 && !x) || (shape == 2 && x == 7) ||
                               (shape == 3 && (!x || !y || x == 7 || y == 15)) ||
                               (shape == 4 && y == 15);
                if (selected != (cursor && visible))
                    invert(ox + i % p->cols * 8 + x, oy + i / p->cols * 16 + y);
            }
    }
}
bool black(int x, int y) { return (bits[y][x / 8] & (128u >> (x % 8))) != 0; }
static void invert(int x, int y) {
    if ((unsigned)x < WIDTH && (unsigned)y < HEIGHT)
        bits[y][x / 8] ^= 128u >> (x % 8);
}
// get_rect.c: XOR the sweep outline without inverting corners twice.
static void box(int x, int y, int right, int bottom) {
    int l = SDL_min(x, right), t = SDL_min(y, bottom);
    int w = SDL_max(3, SDL_abs(right - x)), h = SDL_max(3, SDL_abs(bottom - y));
    for (int i = 1; i < w; i++) {
        invert(l + i, t);
        invert(l + i, t + h);
    }
    for (int i = 0; i < h; i++) {
        invert(l, t + i);
        invert(l + w, t + i);
    }
}
// MGR yz icons are stored with 32 bits per row. The lower 16 rows clear
// the white keyline after ORing the upper plane. The bull is single-plane.
static void icon(const uint8_t *src, int x, int y) {
    int size = src == mouse_bull ? 8 : 16;
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            int u = x + i, v = y + j;
            if ((unsigned)u >= WIDTH || (unsigned)v >= HEIGHT)
                continue;
            int offset = j * 4 + i / 8, mask = 128u >> (i % 8);
            bool ink = src[offset] & mask;
            if (size == 8) {
                if (ink)
                    invert(u, v);
            } else if (src[offset + 64] & mask)
                rect(u, v, 1, 1, 0);
            else if (ink)
                rect(u, v, 1, 1, 1);
        }
}
bool draw(Desktop *d, SDL_Renderer *r, SDL_Texture *tex) {
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH / 8; x++)
            bits[y][x] = def_pattern[(y % 4) * 4 + x % 4];
    memset(plane, 0, sizeof plane);
    for (int i = d->count - 1; i >= 0; i--)
        pane(d, i);
    if (d->menu) {
        rect(d->mx, d->my, d->mw, ITEM_H * d->items + 2 * MB, 1);
        for (int i = 0; i < d->items; i++) {
            int y = d->my + MB + i * ITEM_H;
            rect(d->mx + MB, y, d->mw - 2 * MB, ITEM_H, i == d->hover);
            label(d->mx + MB + 1, y + 1, entry(d, d->menu, i), i == d->hover);
            if (d->menu == APP && d->popup.link[i])
                glyph(d->mx + d->mw - MB - 9, y + 1, '>', i == d->hover);
        }
        int px = SDL_clamp(d->mw / 2 + d->x - d->anchor_x, MB + 3, d->mw - MB - 3);
        int py = SDL_clamp(ITEM_H / 2 + d->y - d->anchor_y, -ITEM_H + HOT,
                           (d->items + 1) * ITEM_H - HOT);
        icon(mouse_bull, d->mx + px - HOT, d->my + MB + py - HOT);
    } else if (d->mode == MOVE)
        box(d->bx, d->by, d->bx + pw(d->p), d->by + ph(d->p));
    else if (d->sweep && d->mode != CUT)
        box(d->anchor_x, d->anchor_y, d->x, d->y);
    else if (d->busy)
        icon(mouse_cup, d->x, d->y);
    else if (d->visible)
        icon(d->mode == CUT ? mouse_cut : d->mode ? mouse_box : mouse_arrow, d->x, d->y);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) {
            bool ink = black(x, y);
            if (d->flash_until && x >= d->flash_x && y >= d->flash_y &&
                x < d->flash_x + d->flash_w && y < d->flash_y + d->flash_h)
                ink = !ink;
            int color = ink;
            if (ink && plane[y][x])
                color = plane[y][x];
            argb[y][x] = 0xff000000u | d->palette[color];
        }
    return present(d, r, tex, argb[0]);
}
bool present(Desktop *d, SDL_Renderer *r, SDL_Texture *tex, const uint32_t *pixels) {
    if (!(SDL_UpdateTexture(tex, NULL, pixels, sizeof(argb[0])) && SDL_RenderClear(r) &&
          SDL_RenderTexture(r, tex, NULL, NULL)))
        return false;
    if (d->snapshot) {
        SDL_Surface *frame = SDL_RenderReadPixels(r, NULL);
        if (!frame)
            return false;
        bool ok = SDL_SaveBMP(frame, d->snapshot);
        SDL_DestroySurface(frame);
        if (!ok)
            return false;
    }
    return SDL_RenderPresent(r);
}
