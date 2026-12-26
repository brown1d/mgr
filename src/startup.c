/*{{{}}}*/
/*{{{  Notes*/
/*                        Copyright (c) 1988 Bellcore
 *                            All Rights Reserved
 *       Permission is granted to copy or use this program, EXCEPT that it
 *       may not be sold for profit, the copyright notice must be reproduced
 *       on copies, and credit should be given to Bellcore where it is due.
 *       BELLCORE MAKES NO WARRANTY AND ACCEPTS NO LIABILITY FOR THIS PROGRAM.
 */

/*

Flash a copyright notice at Mgr startup.  You are not allowed to remove
this, it is a part of the conditions on which you are allowed to use MGR
without paying fees.

*/

/*
 * porter.c  Steve Hawley 4/3/87
 * rehacked 5/18/1988 for extra speed.
 * re-re hacked 6/20/88 for MGR (SAU)
 * re-re-re hacked by broman for use as screensaver.
 */
/*}}}  */
// C17/SDL3 adaptation of src/mgr/copyright.c, startup path only.
#include "mgr.h"
#include "startup.h"
#include <stdlib.h>
#include <stdio.h>

enum { NSTARS = 256, MAXZ = 500, SPEED = 4, SSIZE = 3 };
static const SDL_Rect globe = {(WIDTH - 181) / 2, (HEIGHT - 362) / 4, 181, 181};
static const SDL_Rect notice = {(WIDTH - 472) / 2, (3 * HEIGHT - 166) / 4, 472, 83};
static const uint32_t blue = 0xff001040u;
static uint32_t screen[HEIGHT][WIDTH];
typedef struct {
    int16_t x, y, z;
    uint32_t color;
} Star;

static void logo_blit(SDL_Rect a, const uint8_t *data, uint32_t color) {
    for (int j = 0; j < a.h; j++)
        for (int i = 0; i < a.w; i++)
            screen[a.y + j][a.x + i] =
                (data[j * ((a.w + 7) / 8) + i / 8] & (128 >> (i % 8))) ? color : blue;
}

static bool hole(SDL_Rect a, int x, int y) {
    return x >= a.x - SSIZE && x < a.x + a.w && y >= a.y - SSIZE && y < a.y + a.h;
}
static bool project(Star s, uint32_t color) {
    int x = WIDTH / 2 + s.x / s.z, y = HEIGHT / 2 + s.y / s.z;
    if ((unsigned)x >= WIDTH || (unsigned)y >= HEIGHT)
        return false;
    if (!hole(globe, x, y) && !hole(notice, x, y))
        for (int j = y; j < y + SSIZE && j < HEIGHT; j++)
            for (int i = x; i < x + SSIZE && i < WIDTH; i++)
                screen[j][i] = color;
    return true;
}
static void reset_star(Star *s) {
    s->x = (int16_t)rand();
    s->y = (int16_t)rand();
    s->z = MAXZ;
}
static void fly(Star *stars) {
    for (int i = 0; i < NSTARS; i++) {
        Star *s = &stars[i];
        do {
            reset_star(s);
            s->z = 1 + rand() % MAXZ;
            // colormap.c, 2-bit blue, 3-bit red, 3-bit green.
            unsigned c = rand() & 255;
            s->color = 0xff000000u | ((((c >> 3) & 7) * 255 + 3) / 7 << 16) |
                       (((c & 7) * 255 + 3) / 7 << 8) | ((c >> 6) * 85);
        } while (!project(*s, s->color));
    }
}
static void dofly(Star *stars) {
    for (int i = 0; i < NSTARS; i++) {
        Star *s = &stars[i];
        project(*s, blue);
        if ((s->z -= SPEED) <= 0)
            reset_star(s);
        else
            for (int step = 0; step < 2; step++) {
                s->x -= s->y >> 6;
                s->y += s->x >> 6;
            }
        if (!project(*s, s->color))
            reset_star(s);
    }
}

// The capture and test drive the same event loop as a keyboard user.
bool opening(Desktop *d, SDL_Renderer *r, SDL_Texture *tex, bool test, const char *dir) {
    Star stars[NSTARS];
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            screen[y][x] = blue;
    logo_blit(notice, cr[0], 0xffff6c00u);
    fly(stars);
    d->x = WIDTH / 2;
    d->y = HEIGHT / 2;
    unsigned frame = 0, cups = 0;
    Uint64 next = SDL_GetTicks();
    char path[1024];
    while (cups < 10) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                d->quit = true;
                return true;
            }
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                d->busy = true;
                next = SDL_GetTicks();
            }
            if (e.type == SDL_EVENT_MOUSE_MOTION && !dir && !test) {
                SDL_ConvertEventToRenderCoordinates(r, &e);
                d->x = SDL_clamp((int)e.motion.x, 0, WIDTH - 16);
                d->y = SDL_clamp((int)e.motion.y, 0, HEIGHT - 16);
            }
        }
        Uint64 now = SDL_GetTicks();
        if (now < next) {
            SDL_Delay((Uint32)SDL_min(next - now, 10));
            continue;
        }
        next = now + 100;
        if (dir && (!test || !cups)) {
            if (snprintf(path, sizeof path, "%s/%04u.bmp", dir, frame + cups) >=
                (int)sizeof path)
                return false;
            d->snapshot = path;
        }
        bool ok;
        if (d->busy) {
            ok = draw(d, r, tex);
            cups++;
        } else {
            if (frame) {
                dofly(stars);
                logo_blit(globe, ball[(frame - 1) % 8], 0xffffb43cu);
            }
            ok = present(d, r, tex, screen[0]);
            frame++;
            if ((test && frame == 9) || (dir && frame == 72)) {
                SDL_Event key = {0};
                key.type = SDL_EVENT_KEY_DOWN;
                key.key.key = SDLK_SPACE;
                if (!SDL_PushEvent(&key))
                    return false;
            }
        }
        d->snapshot = NULL;
        if (!ok)
            return false;
    }
    d->busy = false;
    return !test || frame == 9;
}
