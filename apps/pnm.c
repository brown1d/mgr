#include "pnm.h"
#include <ctype.h>

static int start(FILE *in) {
    int c;
    do {
        c = getc(in);
        if (c == '#')
            while (c != EOF && c != '\n')
                c = getc(in);
    } while (isspace(c));
    return c;
}
static int number(FILE *in) {
    int c = start(in), value = 0;
    if (!isdigit(c))
        return -1;
    do {
        value = value * 10 + c - '0';
        if (value > 65535)
            return -1;
        c = getc(in);
    } while (isdigit(c));
    if (c == '#') {
        while (c != EOF && c != '\n')
            c = getc(in);
    }
    if (c == '\r') {
        int next = getc(in);
        if (next != '\n')
            ungetc(next, in);
    }
    return c == EOF || isspace(c) ? value : -1;
}
int pnm_header(FILE *in, Pnm *p) {
    int c = start(in);
    if (c == EOF)
        return ferror(in) ? -1 : 0;
    if (c != 'P')
        return -1;
    p->kind = getc(in) - '0';
    if (p->kind < 1 || p->kind > 6)
        return -1;
    p->width = number(in);
    p->height = number(in);
    p->maximum = p->kind % 3 == 1 ? 1 : number(in);
    return p->width > 0 && p->height > 0 && p->maximum > 0 ? 1 : -1;
}
int pnm_sample(FILE *in, const Pnm *p) {
    if (p->kind == 1) {
        int c = start(in);
        return c == '0' || c == '1' ? c - '0' : -1;
    }
    int v = p->kind < 4 ? number(in) : getc(in);
    if (p->kind >= 5 && p->maximum > 255) {
        int lo = getc(in);
        if (lo < 0 || v < 0)
            return -1;
        v = 256 * v + lo;
    }
    return v > p->maximum ? -1 : v;
}
