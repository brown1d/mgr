#pragma once
#include "color.h"
#ifdef MGR_COLOR
#define SCREEN_DEPTH 8
#else
#define SCREEN_DEPTH 1
#endif
#include <SDL3/SDL.h>
#include <sys/types.h>
enum {
    WIDTH = 1152,
    HEIGHT = 900,
    BORDER = 5,
    COLS = 80,
    ROWS = 24,
    MAX_COLS = (WIDTH - 2 * BORDER) / 8,
    MAX_ROWS = (HEIGHT - 2 * BORDER) / 16,
    CAPACITY = MAX_COLS * MAX_ROWS,
    LIMIT = 8,
    MAX_MAPS = 50,
    MB = 3,
    ITEM_H = 18,
    HOT = 6
};
enum { EV_SHAPE = 5, EV_REDRAW, EV_FOCUS, EV_BLUR, EV_COVER, EV_UNCOVER, EV_MOVE };
typedef struct {
    int count, link[12], page, flags;
    char label[12][48], action[12][80];
} AppMenu;
typedef struct {
    char event[20][128];
    AppMenu menus[8];
    int selected[2];
} Bindings;
typedef struct {
    Bindings *saved;
    Bitmap *images[MAX_MAPS + 1];
    unsigned char *cells;
    int x, y, cols, rows, row, col, pen_x, pen_y, tx, ty, tw, th, mx, my;
    bool positioned, hidden;
    int mask, op, cursor, gx, gy;
    unsigned char fg, bg, ink, paper;
    bool vi, absolute, reverse, nowrap, overstrike, inverse;
    uint32_t modes;
    int dupkey, face;
} State;
typedef struct {
    struct Desktop *desktop;
    int group, number, selected, from;
    bool deleted, positioned;
    char message[2048];
    struct {
        char name[128];
        Bitmap *image;
    } files[8];
    unsigned next_file;
    char *large;
    size_t capacity;
    int x, y, fd, cols, rows;
    pid_t pid;
    unsigned char cells[CAPACITY];
    int row, col, esc[20], esc_cnt, flags;
    bool bad, ansi, penup;
    const struct Face *fonts[100];
    State state, stack[16];
    int overlay;
    int depth, overflow, remaining, payload;
    Bitmap *maps[MAX_MAPS + 1], *download;
    int received, stride;
    unsigned vectors, copies, queries, circles;

    Bindings bindings;
    char bytes[2048];
    int pen_x, pen_y, mouse_x, mouse_y, buttons, tx, ty, tw, th, request;
    int half[5], slave;
    bool client_pty;
    Uint64 deadline;
    bool wants_half;
    bool covered, focused, hide_cursor;
    char input[8192];
    size_t pending;
} Pane;
static inline int pw(const Pane *p) { return p->cols * 8 + 2 * BORDER; }
static inline int ph(const Pane *p) { return p->rows * 16 + 2 * BORDER; }
typedef enum { IDLE, MOVE, RESHAPE, NEW, CUT } Mode;
typedef enum { NONE, ACTIVE, ROOT, FULL, CONFIRM, APP } Menu;
typedef struct Desktop {
    int flash_x, flash_y, flash_w, flash_h;
    Uint64 flash_until;
    int serial;
    uint32_t palette[256];
    bool allocated[256];
    int parent[8], level, current;
    const char *snapshot;
    Pane p[LIMIT]; // front to back
    int count, first, last, mx, my, hover, mw, items, x, y, anchor_x, anchor_y, bx, by, button;
    Mode mode;
    Menu menu;
    AppMenu popup;
    int app_button;
    bool busy, sweep, visible, quit, test, append, emulate_middle;
    char cut[CAPACITY + MAX_ROWS + 1];
} Desktop;
const char *entry(Desktop *, Menu, int);
bool notify(Pane *, int);
Pane *primary(Pane *);
Pane *group_window(Pane *, int);
void make_window(Pane *, int);
void palette_command(Pane *, int);
void dispatch_message(Pane *);
bool list_windows(Pane *, int);
char *reserve_reply(Pane *, size_t);
void app_input(Pane *, const char *);
typedef struct Face {
    const char *name;
    uint8_t pixels[16 * 96];
} Face;
const Face *find_face(const char *);
void stamp_op(const Face *, Bitmap *, int, int, unsigned char, int);
void consume(Pane *, const char *, size_t);
bool start(Pane *, bool);
void resize_pane(Pane *, int, int);
bool pump(Pane *);
bool half_window(Pane *, Pane *);
void send_text(Pane *, const char *);
void finish(Pane *);
bool opening(Desktop *, SDL_Renderer *, SDL_Texture *, bool, const char *);
bool present(Desktop *, SDL_Renderer *, SDL_Texture *, const uint32_t *);
bool draw(Desktop *, SDL_Renderer *, SDL_Texture *);
bool inside(Pane *, int, int);
bool raster_test(void);
bool black(int, int);
void stamp(const Face *, Bitmap *, int, int, unsigned char, bool);
