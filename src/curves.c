// Bellcore win_subs.c uses independently scaled axes and counterclockwise arcs.
#include "blit.h"
#include <math.h>
#include <stdlib.h>

static void curve(Bitmap *m, int x, int y, int rx, int ry, double begin, double sweep, int op) {
    if (!m || rx < 0 || ry < 0 || rx > 4096 || ry > 4096)
        return;
    int r = rx > ry ? rx : ry;
    int steps = (int)ceil(2 * r * sweep) + 1;
    int first_x = 0, first_y = 0, prev_x = 0, prev_y = 0;
    for (int i = 0; i <= steps; i++) {
        double t = begin + sweep * i / steps;
        int u = x + (int)lround(rx * cos(t)), v = y - (int)lround(ry * sin(t));
        if (i && ((u == prev_x && v == prev_y) || (u == first_x && v == first_y)))
            continue;
        if (!i) {
            first_x = u;
            first_y = v;
        }
        point(m, u, v, op);
        prev_x = u;
        prev_y = v;
    }
}
void ellipse(Bitmap *m, int x, int y, int rx, int ry, int op) {
    if (rx < 0 || ry < 0 || rx > 4096 || ry > 4096 || !m)
        return;
    if (!rx || !ry)
        line(m, x - rx, y - ry, x + rx, y + ry, op);
    else
        curve(m, x, y, rx, ry, 0, 2 * acos(-1), op);
}
void arc(Bitmap *m, int x, int y, int ax, int ay, int bx, int by, int op) {
    double radius = hypot((double)ax - x, (double)ay - y);
    if (radius > 4096)
        return;
    double start = atan2((double)y - ay, (double)ax - x);
    double sweep = atan2((double)y - by, (double)bx - x) - start;
    if (sweep <= 0)
        sweep += 2 * acos(-1);
    curve(m, x, y, (int)lround(radius), (int)lround(radius), start, sweep, op);
}
