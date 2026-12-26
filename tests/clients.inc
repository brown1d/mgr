// Launch clients through the same interactive PTY path as users.
static int clients_test(bool extended) {
    const char *apps[] = {"grid 32 24",
                          "hilbert",
                          "bounce -s",
                          "grav -s",
                          "stringart",
                          "test_rop",
                          "mgrshowfont broadway-8x16",
                          "ico -sleep 1",
                          "clock2",
                          "mgrload",
                          "mgrbd"};
    for (int i = extended ? 6 : 0; i < (extended ? 11 : 6); i++) {
        Pane p = {.fd = -1, .cols = 80, .rows = 24};
        CHECK(start(&p, true));
        char commandline[80];
        snprintf(commandline, sizeof(commandline), "exec ./%s\r", apps[i]);
        send_text(&p, commandline);
        Uint64 end = SDL_GetTicks() + (i == 5 ? 24000 : 5000);
        bool ready = false;
        int seen = 0;
        while (SDL_GetTicks() < end) {
            pump(&p);
            if (i == 0)
                ready = p.fd < 0 && p.queries == 1 && p.vectors == 36;
            if (i == 1)
                ready = p.fd < 0 && p.vectors > 16000 && !p.remaining;
            if (i == 2)
                ready = p.vectors >= 6;
            if (i == 3)
                ready = p.queries && p.circles >= 4;
            if (i == 4)
                ready = p.vectors >= 343;
            if (i == 5 && p.copies > (unsigned)seen) {
                // quadrants of the rightmost rectangle: source is top half, dest left half
                for (int s = 0; s < 2; s++)
                    for (int d = 0; d < 2; d++) {
                        bool actual = pixel(p.maps[0], d ? 500 : 565, s ? 120 : 245);
                        if (actual != ((seen >> (s * 2 + d)) & 1))
                            fprintf(stderr, "op%d s%d d%d val%d state %d\n", seen, s, d, actual,
                                    p.state.op);
                        CHECK(actual == ((seen >> (s * 2 + d)) & 1));
                    }
                seen++;
                send_text(&p, "\n");
            }
            if (i == 5)
                ready = seen == 16 && p.fd < 0;
            if (i == 6)
                ready = p.fonts[99] && p.maps[3] && p.copies >= 3 && p.vectors >= 2;
            if (i == 7)
                ready = p.vectors >= 10;
            if (i == 8)
                ready = p.vectors >= 3;
            if (i == 9) {
                // An idle machine can legitimately have an empty load graph.
                if (!seen && p.bindings.event[EV_REDRAW + 2][0]) {
                    CHECK(notify(&p, EV_REDRAW));
                    seen = 1;
                }
                ready = seen && p.queries >= 4;
            }
            if (i == 10)
                ready = p.maps[20] && p.copies > 50;
            if (ready || p.fd < 0)
                break;
            SDL_Delay(3);
        }
        int ink = 0;
        for (int y = 0; y < 384; y++)
            for (int x = 0; x < 640; x++)
                ink += pixel(p.maps[0], x, y);
        printf("%s: %d pixels, %u vectors, %u circles, %u replies, %u copies\n", apps[i], ink,
               p.vectors, p.circles, p.queries, p.copies);
        if (!ready)
            fprintf(stderr, "First row %.80s\n", p.cells);
        if (i == 0)
            CHECK(ink == 20 * 384 + 16 * 640 - 20 * 16);
        finish(&p);
        CHECK(ready && (i == 9 || ink > 20));
    }
    return 0;
}
