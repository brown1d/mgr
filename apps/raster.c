// The MGR pane is the framebuffer for these clients. No host device is opened.
#include <SDL3/SDL.h>
#include "color.h"
#include "client.h"

static Bitmap *capture(void) {
    int w, h;
    if (m_ttyset() < 0)
        return NULL;
    int depth = m_getdepth();
    Bitmap *result = m_getwindowsize(&w, &h) == 0 ? bitmap_depth(w, h, depth) : NULL;
    if (result) {
        int stride = (w * depth + 7) / 8;
        m_bitget(0, stride * h, 0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < stride; x++) {
                int c = getc(m_termin);
                if (c == EOF) {
                    free(result);
                    result = NULL;
                    goto done;
                }
                result->data[y * result->stride + x / 4] |= (uint32_t)c << (24 - 8 * (x % 4));
            }
    }
done:
    m_ttyreset();
    return result;
}

static int print_bitmap(Bitmap *m) {
    bool rotate = m->wide > 640;
    if (rotate && m->high > 640)
        return 1;
    int width = rotate ? m->high : m->wide, height = rotate ? m->wide : m->high;
    printf("\033*640S\033*rA");
    for (int y = 0; y < height; y++) {
        unsigned char row[80] = {0};
        int n = 0;
        for (int x = 0; x < width; x++)
            if (rotate ? pixel(m, y, m->high - 1 - x) : pixel(m, x, y)) {
                row[x / 8] |= 128 >> (x % 8);
                n = x / 8 + 1;
            }
        printf("\033*b%dW", n);
        if (fwrite(row, 1, n, stdout) != (size_t)n)
            return 1;
    }
    return puts("\033*rB") < 0;
}

static int show_bitmap(Bitmap *m, int dx, int dy, bool fade) {
    int stride = (m->wide * m->depth + 7) / 8;
    unsigned char *bytes = calloc(m->high, stride);
    if (!bytes)
        return 1;
    if (m_ttyset() < 0) {
        free(bytes);
        return 1;
    }
    m_push(P_BITOP | P_FLAGS);
    m_setmode(M_ABS);
    m_func(12);
    for (int step = 0; step <= (fade ? 16 : 0); step++) {
        for (int y = 0; y < m->high; y++)
            for (int x = 0; x < stride; x++) {
                int index = y * stride + x;
                if (!step)
                    bytes[index] = m->data[y * m->stride + x / 4] >> (24 - 8 * (x % 4));
                else if (m->depth == 8) {
                    if (((x + 5 * y) & 15) == step - 1)
                        bytes[index] = 0;
                } else
                    for (int bit = 0; bit < 8; bit++)
                        if (((x * 8 + bit + 5 * y) & 15) == step - 1)
                            bytes[index] &= ~(128 >> bit);
            }
        m_bitcld(m->wide, m->high, dx, dy, m->depth, stride * m->high);
        fwrite(bytes, stride, m->high, m_termout);
        m_flush();
        if (fade)
            SDL_Delay(40);
    }
    m_pop();
    m_ttyreset();
    m_flush();
    free(bytes);
    return ferror(m_termout) != 0;
}

static int magnify(Bitmap *m, int scale) {
    SDL_Window *w = NULL;
    SDL_Renderer *r = NULL;
    SDL_Texture *tex = NULL;
    uint32_t *pixels = malloc(sizeof(*pixels) * m->wide * m->high);
    int status = 1;
    if (!pixels || !SDL_Init(SDL_INIT_VIDEO) ||
        !SDL_CreateWindowAndRenderer("MGR magnifier", 800, 600, SDL_WINDOW_RESIZABLE, &w, &r))
        goto done;
    uint32_t palette[256];
    color_palette(palette);
    bool known[256] = {0};
    for (int i = 0; i < m->wide * m->high; i++) {
        int c = bitmap_value(m, i % m->wide, i / m->wide);
        if (!known[c]) {
            unsigned red, green, blue, max;
            if (m_ttyset() < 0)
                goto done;
            if (!m_getpalette(c, &red, &green, &blue, &max) && max == 255)
                palette[c] = (red << 16) | (green << 8) | blue;
            m_ttyreset();
            known[c] = true;
        }
        pixels[i] = 0xff000000 | palette[c];
    }
    tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, m->wide,
                            m->high);
    if (!tex || !SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST) ||
        !SDL_UpdateTexture(tex, NULL, pixels, m->wide * 4))
        goto done;
    float x = 0, y = 0;
    for (;;) {
        int width, height;
        if (!SDL_GetRenderOutputSize(r, &width, &height))
            goto done;
        SDL_FRect rect = {x * SDL_min(0, width - m->wide * scale),
                          y * SDL_min(0, height - m->high * scale), m->wide * scale,
                          m->high * scale};
        if (!SDL_RenderClear(r) || !SDL_RenderTexture(r, tex, NULL, &rect) ||
            !SDL_RenderPresent(r))
            goto done;
        SDL_Event e;
        if (!SDL_WaitEvent(&e))
            goto done;
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_KEY_DOWN ||
            e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            break;
        if (e.type == SDL_EVENT_MOUSE_MOTION && width && height) {
            x = e.motion.x / width;
            y = e.motion.y / height;
        }
        if (e.type == SDL_EVENT_MOUSE_WHEEL)
            scale = SDL_clamp(scale + (e.wheel.y > 0 ? 1 : -1), 1, 32);
    }
    status = 0;
done:
    free(pixels);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return status;
}

int main(int argc, char **argv) {
    const char *name = strrchr(argv[0], '/');
    name = name ? name + 1 : argv[0];
    bool printer = !strcmp(name, "tjfilter"), show = !strcmp(name, "show"),
         fade = !strcmp(name, "fade");
    bool dump = !strcmp(name, "screendump") || !strcmp(name, "snap");
    bool reverse = argc > 1 && !strcmp(argv[1], "-r");
    int i = 1 + reverse;
    if (argc - i > (show ? 2 : printer || dump || fade ? 0 : 1))
        return 2;
    if (!printer && (!getenv("TERM") || strcmp(getenv("TERM"), "mgr"))) {
        fprintf(stderr, "%s requires an MGR window\n", name);
        return 1;
    }
    if (!printer && (m_setup(M_FLUSH | M_MODEOK) & M_DEBUG))
        return 1;
    Bitmap *m = (printer || show) ? bitmap_read(stdin) : capture();
    if (!m)
        return 1;
    if (reverse)
        bit_blit(m, 0, 0, m->wide, m->high, 5, NULL, 0, 0);
    int rc;
    if (dump)
        rc = !bitmap_write(stdout, m);
    else if (printer)
        rc = print_bitmap(m);
    else if (show || fade)
        rc = show_bitmap(m, i < argc ? atoi(argv[i]) : 0, i + 1 < argc ? atoi(argv[i + 1]) : 0,
                         fade);
    else
        rc = magnify(m, i < argc ? SDL_clamp(atoi(argv[i]), 1, 32) : 3);
    free(m);
    return rc || fflush(stdout);
}
