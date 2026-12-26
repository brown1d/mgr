// Snapshot-based pixel oracle independent of the word traversal and clipping.
static int blit_test(void) {
    enum { W = 99, H = 11 };
    Bitmap *m = bitmap(W, H), *other = bitmap(W, H);
    CHECK(m && other);
    uint32_t seed = 389;
    for (int op = 0; op < 16; op++)
        for (int trial = 0; trial < 240; trial++) {
            int a[6];
            for (int j = 0; j < 6; j++) {
                seed = seed * 1664525u + 1013904223u;
                a[j] = (int)((seed >> 8) % (j % 2 ? 16 : 135)) - (j % 2 ? 4 : 30);
            }
            int dx = a[0], dy = a[1], w = a[2], h = a[3], sx = a[4], sy = a[5];
            if (trial < 32) {
                dx = trial;
                dy = trial % 5;
                sx = 31 - trial;
                sy = 4 - dy;
                w = 68;
                h = 7;
            }
            const Bitmap *src = trial < 100 ? m : trial < 180 ? other : NULL;
            bool before[H][W], source[H][W];
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    seed = seed * 1664525u + 1013904223u;
                    point(m, x, y, (seed >> 31) ? 15 : 0);
                    point(other, x, y, (seed & 0x10000) ? 15 : 0);
                    before[y][x] = pixel(m, x, y);
                    source[y][x] = !src || pixel(src, x, y);
                }
            bit_blit(m, dx, dy, w, h, op, src, sx, sy);
            if (w < 0) {
                dx += w;
                w = -w;
            }
            if (h < 0) {
                dy += h;
                h = -h;
            }
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    int u = sx + x - dx, v = sy + y - dy;
                    bool expected = before[y][x];
                    if (x >= dx && y >= dy && x < dx + w && y < dy + h &&
                        (!src || (u >= 0 && v >= 0 && u < W && v < H))) {
                        int s = !src || source[v][u];
                        expected = (op >> (s * 2 + expected)) & 1;
                    }
                    if (pixel(m, x, y) != expected)
                        fprintf(stderr, "op%d trial%d (%d,%d) d%d,%d wh%d,%d s%d,%d exp%d\n",
                                op, trial, x, y, dx, dy, w, h, sx, sy, expected);
                    CHECK(pixel(m, x, y) == expected);
                }
        }
    free(m);
    free(other);
    return 0;
}
static int protocol_test(void) {
    const char stream[] = "\0337S\03315b\0331,2,33,4b\03312b\0334,4,33,4,1,2b"
                          "\0331,32,20B\0330,0,20,12,4,4,1,0b\03370,20,20,12,0,0,0,1b"
                          "\0338,2,0,0,1,2D\033\n\03311,13g\0334:\210\231\230\207\033-1;0;6;0l"
                          "\033128P\0337s\033p\0330,0Mabc\0331,0M\033A!";
    for (size_t split = 0; split < sizeof(stream); split++) {
        Pane p = {.fd = -1, .cols = 20, .rows = 5};
        consume(&p, stream, split);
        consume(&p, stream + split, sizeof(stream) - 1 - split);
        CHECK(p.state.absolute && !p.remaining && !memcmp(p.cells, "a!bc", 4));
        CHECK(pixel(p.maps[0], 70, 20) && pixel(p.maps[0], 89, 23) &&
              !pixel(p.maps[0], 90, 20));
        CHECK(p.vectors == 3 && p.copies == 3);
        finish(&p);
    }
    Pane t = {.cols = 20, .rows = 5, .fd = -1};
    const char bytes[] = "\0337S\0338,2,0,0,1,2D\033\n";
    for (size_t i = 0; i < sizeof(bytes) - 1; i++)
        consume(&t, bytes + i, 1);
    CHECK(pixel(t.maps[0], 3, 0) && pixel(t.maps[0], 6, 1) && !pixel(t.maps[0], 7, 1));
    const char query[] =
        "\0331,10,5B\0331,2,3,1O\0331,2,3,-1O\0331,2,3,0O\0331,2,3O\0334,2M\03311I";
    consume(&t, query, sizeof(query) - 1);
    CHECK(!strcmp(t.input, "1\n0\n4 2 0 0 0\n"));
    const char bindings[] = "\0331,10m|Hi|Lo|a||\0331m\033-2,4eM%p\n";
    for (size_t i = 0; i < sizeof(bindings) - 1; i++)
        consume(&t, bindings + i, 1);
    CHECK(t.bindings.selected[0] == 1 && t.bindings.menus[1].count == 2);
    CHECK(!strcmp(t.bindings.menus[1].action[0], "a"));
    CHECK(!strcmp(t.bindings.event[0], "M%p\n"));
    const char push[] = "\03332771P";
    consume(&t, push, sizeof(push) - 1);
    CHECK(!t.bindings.selected[0] && !t.bindings.event[0][0]);
    consume(&t, "\033p", 2);
    CHECK(t.bindings.selected[0] == 1 && !strcmp(t.bindings.event[0], "M%p\n"));
    const char faces[] = "\0334P\0333,13Fbroadway-8x16\0333FQ\0333I\033p";
    for (size_t i = 0; i < sizeof(faces) - 1; i++)
        consume(&t, faces + i, 1);
    CHECK(strstr(t.input, "8 16 3 broadway-8x16\n") && t.state.face == 0);
    CHECK(t.fonts[3] && !find_face("missing"));
    finish(&t);
    static Desktop desk;
    desk.count = 1;
    Pane *owner = desk.p;
    *owner = (Pane){.desktop = &desk, .group = 7, .cols = 40, .rows = 10, .fd = -1};
    const char commands[] =
        "\0337S\03320,40,8,5o\03360,20,68,20,60,12o"
        "\0331,10m|Hi|Lo|a||\0331,0,2,0m\0333Ycut"
        "\0331,2048,2048B\0331,2047,2047,1O\0331,524288,0U"
        "\0331,4>save\0331B\0331,4<save"
        "\0333,1,2,3,255K\0333K\03340,40,320,160Z\0331Zchild\0330Zparent\0333|hey";
    for (size_t i = 0; i < sizeof commands - 1; i++)
        consume(owner, commands + i, 1);
    CHECK(owner->bindings.menus[1].link[0] == 2 && !strcmp(desk.cut, "cut"));
    CHECK(pixel(owner->maps[0], 28, 40) && pixel(owner->maps[0], 20, 35));
    CHECK(pixel(owner->maps[0], 68, 20) && pixel(owner->maps[0], 60, 12) &&
          !pixel(owner->maps[0], 52, 20));
    CHECK(owner->large && owner->large[524287] == 1 && pixel(owner->maps[1], 2047, 2047));
    const char answers[] = "2048 2048 1\nCOLOR 3 1 2 3 255\n1\n";
    CHECK(owner->pending == 524288 + sizeof answers - 1 &&
          !memcmp(owner->large + 524288, answers, sizeof answers - 1));
    CHECK(desk.count == 2 && !memcmp(desk.p[1].cells, "child", 5) &&
          !memcmp(owner->cells, "parent", 6));
    CHECK(!strcmp(desk.p[1].message, "hey") && desk.p[1].from == 7);
    const char save[] = "\03332856P\fother\033p\0331,0Z";
    consume(owner, save, sizeof save - 1);
    CHECK(!memcmp(owner->cells, "parent", 6) && owner->col == 6 &&
          pixel(owner->maps[1], 2047, 2047));
    CHECK(desk.p[1].deleted);
    const char layer[] = "\03317Soverlay\03317s";
    consume(owner, layer, sizeof layer - 1);
    CHECK(!owner->overlay && !memcmp(owner->cells, "parent", 6));
    finish(&desk.p[1]);
    finish(owner);
    return 0;
}

#ifdef MGR_COLOR
static int color_test(void) {
    Pane p = {.cols = 40, .rows = 12, .fd = -1};
    const char data[] =
        "\0337S\0337I\0332,3b\03310,10,8,8b\0335,1,0,0,8,2,5D\001\002\003\004\377"
        "\0332,5,0U\0332,4,0O\0333,2,0,0,1,3,2D\200\100";
    for (size_t i = 0; i < sizeof data - 1; i++)
        consume(&p, data + i, 1);
    const char reply[] = "localhost 1152 900 5 8\n\001\002\003\004\377255\n";
    CHECK(p.pending == sizeof reply - 1 && !memcmp(p.input, reply, p.pending));
    Bitmap *m = p.maps[0];
    CHECK(m->depth == 8 && bitmap_value(m, 11, 11) == 2);
    bit_blit(m, 0, 0, 3, 2, indexed_op(12, 8, 11), p.maps[3], 0, 0);
    CHECK(bitmap_value(m, 0, 0) == 8 && bitmap_value(m, 1, 0) == 11 &&
          bitmap_value(m, 1, 1) == 8);
    bit_blit(m, 0, 0, 5, 1, 12, p.maps[2], 0, 0);
    bit_blit(m, 1, 0, 5, 1, 12, m, 0, 0);
    CHECK(bitmap_value(m, 5, 0) == 255 && bitmap_value(m, 3, 0) == 3);
    FILE *fp = tmpfile();
    CHECK(fp && bitmap_write(fp, p.maps[2]));
    rewind(fp);
    Bitmap *copy = bitmap_read(fp);
    CHECK(copy && copy->depth == 8 && bitmap_value(copy, 4, 0) == 255);
    free(copy);
    fclose(fp);
    finish(&p);
    Pane big = {.cols = 80, .rows = 24, .fd = -1};
    const char full[] = "\0337S\0331,2048,2048,8B\0331,2047,2047,93O\0331,4194304,0U";
    consume(&big, full, sizeof full - 1);
    CHECK(big.pending == 4194304 && big.large && big.large[4194303] == 93);
    finish(&big);
    return 0;
}
#endif
