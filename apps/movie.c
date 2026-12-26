// Portable reader for Bellcore movie(5). Records are big endian. Raster rows
// are padded to 32 bits and never interpreted as native machine words.
#include "blit.h"
#include <SDL3/SDL.h>
#include <mgr/share.h>
#include <stdlib.h>
#include <string.h>

static Bitmap *maps[MAX_MAPS];
static int screen = -1, threshold = 2;
static unsigned count;
static const char *prefix = "map.";
static bool first, render, reduce, timing, extract;
static uint32_t previous, begin;
static bool started;
static int speed = 100;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint32_t pixels[2048 * 2048];

static bool display(Bitmap *m) {
    if (!m)
        return true;
    if (!window) {
        if (!SDL_Init(SDL_INIT_VIDEO) ||
            !SDL_CreateWindowAndRenderer("MGR movie", m->wide, m->high, SDL_WINDOW_RESIZABLE,
                                         &window, &renderer))
            return false;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event))
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE))
            return false;
    if (!texture || texture->w != m->wide || texture->h != m->high) {
        SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, m->wide, m->high);
        if (!texture)
            return false;
    }
    for (int y = 0; y < m->high; y++)
        for (int x = 0; x < m->wide; x++)
            pixels[y * m->wide + x] = pixel(m, x, y) ? 0xff000000 : 0xffffffff;
    return SDL_UpdateTexture(texture, NULL, pixels, m->wide * 4) &&
           SDL_RenderTexture(renderer, texture, NULL, NULL) && SDL_RenderPresent(renderer);
}
static Bitmap *half(Bitmap *src) {
    Bitmap *out = bitmap((src->wide + 1) / 2, (src->high + 1) / 2);
    if (!out)
        return NULL;
    for (int y = 0; y < out->high; y++)
        for (int x = 0; x < out->wide; x++) {
            int sum = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++)
                    sum += pixel(src, x * 2 + i, y * 2 + j);
            if (sum >= threshold)
                point(out, x, y, 15);
        }
    return out;
}
static int word(FILE *in) {
    int a = getc(in), b = getc(in);
    return a < 0 || b < 0 ? -1 : a * 256 + b;
}
static void emit(int v) {
    putchar(v >> 8);
    putchar(v & 255);
}
static int records(FILE *in) {
    static const int sizes[] = {0, 8, 5, 5, 3, 4, 1, 4, 2, -1, 1, 6};
    size_t allocated = 0;
    for (;;) {
        int high = getc(in);
        if (high == EOF)
            return ferror(in) ? 1 : 0;
        int low = getc(in);
        if (high || low < 0 || low >= 192 || sizes[low >> 4] < 0)
            return 1;
        int type = low & 240, op = low & 15, n = sizes[low >> 4], a[8] = {0};
        for (int i = 0; i < n; i++)
            if ((a[i] = word(in)) < 0)
                return 1;
        if (reduce)
            emit(low);
        if (type == T_NOP) {
            for (int i = 0; i < op; i++) {
                int c = getc(in);
                if (c < 0)
                    return 1;
                if (reduce)
                    putchar(c);
            }
            continue;
        }
        int id = a[0];
        if (type == T_TIME) {
            uint32_t now = (uint32_t)a[0] << 16 | a[1];
            if (!started)
                begin = now;
            if (render) {
                if (screen >= 0 && !display(maps[screen]))
                    return 1;
                if (started && now > previous)
                    SDL_Delay((Uint32)SDL_min(5000ULL, 1000ULL * (now - previous) / speed));
            }
            previous = now;
            started = true;
        } else if (type != T_MARK) {
            if (id >= MAX_MAPS)
                return 1;
            Bitmap *m = maps[id];
            if (type == T_DATA || type == T_SCREEN) {
                if (m)
                    allocated -= (size_t)m->stride * m->high;
                free(m);
                maps[id] = NULL;
                m = maps[id] = bitmap(a[1], a[2]);
                if (!m || (allocated += (size_t)m->stride * m->high) > 16 * 1024 * 1024)
                    return 1;
                if (type == T_SCREEN || screen < 0)
                    screen = id;
                if (a[3]) {
                    for (int i = 0; i < m->stride * m->high; i++) {
                        int u = word(in), v = word(in);
                        if (u < 0 || v < 0)
                            return 1;
                        m->data[i] = (uint32_t)u << 16 | v;
                    }
                    if (extract && (!first || id == screen)) {
                        char path[4096];
                        int len = first ? snprintf(path, sizeof path, "%s", prefix)
                                        : snprintf(path, sizeof path, "%s%03u:%dx%d", prefix,
                                                   count++, a[1], a[2]);
                        if (len < 0 || len >= (int)sizeof path)
                            return 1;
                        FILE *file = fopen(path, "wb");
                        if (!file)
                            return 1;
                        bool ok = bitmap_write(file, m);
                        if (fclose(file) || !ok)
                            return 1;
                        if (first)
                            return 0;
                    }
                }
            } else if (type == T_KILL) {
                for (int i = id; i < (id ? id + 1 : MAX_MAPS); i++)
                    if (maps[i]) {
                        allocated -= (size_t)maps[i]->stride * maps[i]->high;
                        free(maps[i]);
                        maps[i] = NULL;
                    }
            } else if (m && !reduce) {
                switch (type) {
                case T_WRITE:
                    bit_blit(m, (int16_t)a[1], (int16_t)a[2], a[3], a[4], op, NULL, 0, 0);
                    break;
                case T_BLIT:
                    if (a[1] >= MAX_MAPS || !maps[a[1]])
                        return 1;
                    bit_blit(m, (int16_t)a[2], (int16_t)a[3], a[4], a[5], op, maps[a[1]],
                             (int16_t)a[6], (int16_t)a[7]);
                    break;
                case T_LINE:
                    line(m, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], op);
                    break;
                case T_POINT:
                    point(m, a[1], a[2], op);
                    break;
                case T_BYTESCROLL:
                    bit_blit(m, a[1], a[2], a[3], a[4], 12, m, a[1], a[2] + (int16_t)a[5]);
                    break;
                }
            }
        }
        if (reduce) {
            bool image = type == T_DATA || type == T_SCREEN;
            for (int i = 0; i < n; i++) {
                int v = a[i];
                if (image && (i == 1 || i == 2))
                    v = (v + 1) / 2;
                else if (!image && type != T_TIME && type != T_MARK &&
                         i >= (type == T_BLIT ? 2 : 1))
                    v = (uint16_t)((int16_t)v / 2);
                emit(v);
            }
            if (image && a[3]) {
                Bitmap *small = half(maps[id]);
                if (!small)
                    return 1;
                for (int i = 0; i < small->stride * small->high; i++) {
                    emit(small->data[i] >> 16);
                    emit(small->data[i] & 65535);
                }
                free(small);
            }
        }
    }
}
int main(int argc, char **argv) {
    const char *name = strrchr(argv[0], '/');
    name = name ? name + 1 : argv[0];
    reduce = !strcmp(name, "shrink");
    timing = !strcmp(name, "time_it");
    extract = !strcmp(name, "get_maps");
    bool single = !strcmp(name, "shrink_map");
    if (single || reduce) {
        if (argc == 2)
            threshold = atoi(argv[1]);
        if (argc > 2 || threshold < 1 || threshold > 4)
            return 2;
        if (single) {
            Bitmap *src = bitmap_read(stdin), *out = src ? half(src) : NULL;
            int err = !out || !bitmap_write(stdout, out);
            free(src);
            free(out);
            return err;
        }
    }
    FILE *in = stdin;
    bool dump = false;
    if (extract) {
        first = argc > 1 && !strcmp(argv[1], "-f");
        if (argc > 1 + first)
            prefix = argv[1 + first];
    } else if (!reduce) {
        int i = 1;
        if (i < argc && !strcmp(argv[i], "--dump")) {
            dump = true;
            i++;
        }
        if (i + 1 < argc && !strcmp(argv[i], "-s")) {
            speed = atoi(argv[i + 1]);
            i += 2;
        }
        if (speed < 1 || i + 1 < argc)
            return 2;
        if (i < argc && strcmp(argv[i], "-"))
            in = fopen(argv[i], "rb");
        if (!in)
            return 1;
        render = !timing && !dump;
    }
    int err = records(in);
    if (in != stdin)
        fclose(in);
    if (!err && timing)
        printf("%.2f seconds\n", (previous - begin) / 100.0);
    if (!err && (dump || render)) {
        Bitmap *last = screen < 0 ? NULL : maps[screen];
        err = !last || !(dump ? bitmap_write(stdout, last) : display(last));
        if (!err && render)
            SDL_Delay(250);
    }
    for (int i = 0; i < MAX_MAPS; i++)
        free(maps[i]);
    if (render) {
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
    if (err)
        fprintf(stderr, "%s: unreadable movie or output error\n", name);
    return err || fflush(stdout);
}
