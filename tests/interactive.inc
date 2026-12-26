static void settle(Desktop *d, int ms) {
    Uint64 until = SDL_GetTicks() + ms;
    while (SDL_GetTicks() < until) {
        service(d);
        SDL_Delay(4);
    }
}
static void click_at(Desktop *d, int x, int y, int button) {
    SDL_Event e = {
        .button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .button = button, .x = x, .y = y}};
    event(d, &e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event(d, &e);
}
static unsigned hash_rect(Pane *p, int x, int y, int width, int height) {
    unsigned h = 2166136261u;
    for (int j = y; j < y + height; j++)
        for (int i = x; i < x + width; i++)
            h = (h ^ pixel(p->maps[0], i, j)) * 16777619u;
    return h;
}
#define AWAIT(condition)                                                                       \
    do {                                                                                       \
        Uint64 deadline = SDL_GetTicks() + 3500;                                               \
        while (!(condition) && SDL_GetTicks() < deadline)                                      \
            settle(d, 10);                                                                     \
        CHECK(condition);                                                                      \
    } while (0)
static int interactive_test(Desktop *d, SDL_Renderer *r, SDL_Texture *tex, const char *path) {
    Pane *p = d->p;
    AWAIT(d->count == 4 && p[0].bindings.selected[0] == 2 && p[0].queries >= 2 &&
          p[1].copies >= 4 && p[2].copies >= 210 && p[3].vectors > 10);
    settle(d, 80);
    CHECK(!strcmp(p->bindings.menus[2].label[1], "disable alarm"));
    // Press, slide and release through the application's downloaded menu.
    press(d, 2);
    motion(d, 1007, 226);
    CHECK(d->menu == APP && d->hover == 1);
    release(d, 2);
    AWAIT(p->bindings.selected[0] == 1);
    press(d, 2);
    motion(d, 1007, 244);
    release(d, 2);
    AWAIT(p->bindings.selected[0] == 2);
    unsigned queries = p->queries;
    motion(d, 980, 174);
    press(d, 3);
    AWAIT(contains(p, "07:30"));
    release(d, 3);
    settle(d, 80);
    notify(p, EV_REDRAW);
    AWAIT(p->queries >= queries + 2);
    unsigned eyes = hash_rect(&p[1], 0, 0, 296, 176);
    motion(d, 52, 730);
    AWAIT(hash_rect(&p[1], 0, 0, 296, 176) != eyes);
    // Activate the maze and walk one step through the corridor.
    click_at(d, 180, 330, 1);
    unsigned view = hash_rect(p, 0, 0, 536, 520);
    SDL_Event key = {.text = {.type = SDL_EVENT_TEXT_INPUT, .text = "f"}};
    event(d, &key);
    AWAIT(hash_rect(p, 0, 0, 536, 520) != view);
    unsigned maze_queries = p->queries;
    notify(p, EV_REDRAW);
    AWAIT(p->queries >= maze_queries + 2);
    // Board has a real backend. Reject e2-e5, then accept e2-e4 and draw the reply.
    click_at(d, 635, 510, 1);
    CHECK(p->maps[1] && p->maps[1]->wide == 96 && p->maps[1]->high == 224);
    unsigned pawn = hash_rect(p, 128, 192, 32, 32);
    click_at(d, 772, 708, 2);
    click_at(d, 772, 612, 2);
    AWAIT(contains(p, "huh?"));
    CHECK(hash_rect(p, 128, 192, 32, 32) == pawn);
    click_at(d, 772, 708, 2);
    click_at(d, 772, 644, 2);
    AWAIT(contains(p, "e2e4 e7e5") && hash_rect(p, 128, 192, 32, 32) != pawn);
    settle(d, 120);
    CHECK(hash_rect(p, 128, 128, 32, 32) == pawn);
    click_at(d, 984, 208, 1);
    settle(d, 220);
    press(d, 2);
    motion(d, 1019, 226);
    CHECK(d->menu == APP && d->hover == 1);
    d->snapshot = path;
    CHECK(draw(d, r, tex));
    d->snapshot = NULL;
    release(d, 2);
    // Reshape eyes using the system menu. Expect new offscreen bitmaps.
    click_at(d, 720, 120, 1);
    click_at(d, 720, 120, 1);
    CHECK(d->mode == RESHAPE);
    motion(d, 623, 95);
    press(d, 1);
    motion(d, 889, 249);
    release(d, 1);
    AWAIT(p->maps[1] && p->maps[1]->wide == 128 && p->maps[1]->high == 144);
    CHECK(d->count == 4);
    return 0;
}
#undef AWAIT
