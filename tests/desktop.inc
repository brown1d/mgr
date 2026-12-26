#include <sys/ioctl.h>
#define CHECK(expr)                                                                            \
    do {                                                                                       \
        if (!(expr)) {                                                                         \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #expr);                            \
            return 1;                                                                          \
        }                                                                                      \
    } while (0)
static bool contains(Pane *p, const char *s) {
    char buf[CAPACITY + 1];
    memcpy(buf, p->cells, CAPACITY);
    buf[CAPACITY] = 0;
    return strstr(buf, s) != NULL;
}
static int checks(Desktop *d, SDL_Renderer *r, SDL_Texture *tex) {
    CHECK(raster_test());
    Pane t = {.cols = 80, .rows = 24};
    consume(&t, "\f\0334,", 4);
    consume(&t, "2M\033iA\033nB", 8);
    CHECK(t.cells[164] == ('A' | 128) && t.cells[165] == 'B');
    for (int i = 0; i < 30; i++)
        consume(&t, "\r\nX", 3);
    CHECK(t.row == 23 && t.cells[0] == 'X');
    finish(&t);
    Pane *a = &d->p[0], *b = &d->p[1];
    send_text(a, "printf 'one-%d\\n' 42\r");
    send_text(b, "printf 'two-%d\\n' 73\r");
    Uint64 end = SDL_GetTicks() + 4000;
    while (SDL_GetTicks() < end && (!contains(a, "one-42") || !contains(b, "two-73"))) {
        pump(a);
        pump(b);
        SDL_Delay(5);
    }
    CHECK(contains(a, "one-42") && contains(b, "two-73"));
    CHECK(!contains(a, "two-73") && !contains(b, "one-42"));
    CHECK(draw(d, r, tex));
    CHECK(black(a->x + 3, a->y + 3) && !black(a->x + 4, a->y + 4));
    CHECK(black(b->x + 1, b->y + 1) && !black(b->x + 2, b->y + 2));
    CHECK(black(0, 0) && !black(1, 0) && black(1, 1) && black(3, 2));
    motion(d, 104, 256);
    CHECK(draw(d, r, tex) && black(105, 257) && !black(104, 257));
    motion(d, 90, 100);
    press(d, 1);
    CHECK(d->menu == ACTIVE && d->mw == 64 && d->items == 7 && d->hover == 0);
    CHECK(draw(d, r, tex) && black(90, 100) && black(94, 104) && !black(94, 122));
    motion(d, 90, 118);
    release(d, 1);
    CHECK(d->mode == MOVE);
    motion(d, 120, 128);
    CHECK(draw(d, r, tex) && a->x == 44);
    press(d, 1);
    release(d, 1);
    CHECK(a->x == 74 && a->y == 50);
    motion(d, 90, 100);
    press(d, 1);
    motion(d, 90, 136);
    release(d, 1);
    CHECK(d->mode == CUT && draw(d, r, tex));
    motion(d, 104, 256);
    CHECK(draw(d, r, tex) && black(104, 258) && !black(105, 258));
    memcpy(a->cells, "hello", 5);
    motion(d, 79, 55);
    press(d, 1);
    motion(d, 111, 55);
    release(d, 1);
    CHECK(!strcmp(d->cut, "hello"));
    motion(d, 650, 590);
    press(d, 1);
    release(d, 1);
    CHECK(contains(a, "two-73"));
    press(d, 2);
    release(d, 2);
    CHECK(a->pending == 5 && !memcmp(a->input, "hello", 5));
    press(d, 1);
    release(d, 1);
    CHECK(d->mode == RESHAPE && draw(d, r, tex));
    motion(d, 104, 256);
    CHECK(draw(d, r, tex) && black(105, 257) && !black(110, 263));
    motion(d, 400, 370);
    press(d, 1);
    motion(d, 890, 700);
    release(d, 1);
    CHECK(a->cols == 60 && a->rows == 20);
    struct winsize size;
    CHECK(ioctl(a->fd, TIOCGWINSZ, &size) == 0 && size.ws_col == 60 && size.ws_row == 20);
    motion(d, 1, 200);
    press(d, 1);
    CHECK(d->menu == ROOT);
    release(d, 1);
    CHECK(d->mode == NEW);
    motion(d, 210, 200);
    press(d, 1);
    motion(d, 680, 590);
    release(d, 1);
    CHECK(d->count == 3 && draw(d, r, tex));
    motion(d, 280, 255);
    press(d, 1);
    motion(d, 280, 255 + 6 * 18);
    release(d, 1);
    CHECK(d->count == 2);
    motion(d, 1151, 899);
    CHECK(draw(d, r, tex));
    press(d, 1);
    CHECK(draw(d, r, tex) && d->mx + d->mw <= WIDTH);
    motion(d, 1151, 700);
    release(d, 1);
    CHECK(!d->menu && !d->mode);
    motion(d, 10, 10);
    press(d, 1);
    motion(d, 10, 46);
    release(d, 1);
    CHECK(d->menu == CONFIRM);
    press(d, 1);
    release(d, 1);
    CHECK(!d->quit && !d->menu);
    SDL_Event down = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                 .button = SDL_BUTTON_LEFT,
                                 .x = 470,
                                 .y = 500}};
    SDL_Event up = {
        .button = {
            .type = SDL_EVENT_MOUSE_BUTTON_UP, .button = SDL_BUTTON_LEFT, .x = 470, .y = 608}};
    event(d, &down);
    CHECK(d->menu == ACTIVE);
    event(d, &up);
    CHECK(d->count == 2 && d->mode == RESHAPE);
    SDL_Event escape = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_ESCAPE}};
    event(d, &escape);
    CHECK(d->mode == IDLE);
    send_text(&d->p[0], "\025trans && printf 'transfer-%d\\n' 204\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && !contains(&d->p[0], "transfer-204")) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(contains(&d->p[0], "transfer-204"));
    send_text(&d->p[0], "screendump | show && printf 'roundtrip-%d\\n' 42\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && !contains(&d->p[0], "roundtrip-42")) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(contains(&d->p[0], "roundtrip-42"));
    send_text(&d->p[0], "SHELL=/bin/sh mtx 1 && printf 'mux-end-%d\\n' 1\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && !contains(d->p, "MGR shell 1")) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(d->count == 3 && contains(d->p, "MGR shell 1"));
    send_text(d->p, "printf 'nested-%d\\n' 17\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && !contains(d->p, "nested-17")) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(contains(d->p, "nested-17"));
    send_text(d->p, "exit\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && !contains(d->p, "mux-end-1")) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(d->count == 2 && contains(d->p, "mux-end-1"));
    send_text(&d->p[0], "mnew /bin/sh -c 'echo half-ready; sleep 1'\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end && (d->count != 3 || !contains(&d->p[0], "half-ready"))) {
        service(d);
        SDL_Delay(5);
    }
    CHECK(d->count == 3 && contains(&d->p[0], "half-ready"));
    send_text(&d->p[1], "many 1\r");
    end = SDL_GetTicks() + 3000;
    while (SDL_GetTicks() < end) {
        service(d);
        int found = 0;
        for (int j = 0; j < d->count; j++)
            if (d->p[j].number && contains(&d->p[j], "Window "))
                found++;
        if (found == 2)
            return 0;
        SDL_Delay(5);
    }
    CHECK(false);
    return 1;
}
