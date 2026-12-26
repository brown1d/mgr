// The subset of the PBM interface used by the archived printer drivers.
#pragma once
#include "pnm.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define PBM_WHITE 0
#define RPBM_FORMAT 4
typedef unsigned char bit;
static bit *storage;
static bit *rows_ptr[48];
static bit **pbm_allocarray(int w, int h) {
    free(storage);
    storage = calloc((size_t)w, h);
    if (!storage || h > 48)
        exit(1);
    for (int i = 0; i < h; i++)
        rows_ptr[i] = storage + i * w;
    return rows_ptr;
}
static void pbm_readpbminit(FILE *in, int *w, int *h, int *format) {
    Pnm p;
    int result = pnm_header(in, &p);
    if (!result)
        exit(0);
    if (result < 0 || (p.kind != 1 && p.kind != 4))
        exit(1);
    *w = p.width;
    *h = p.height;
    *format = p.kind;
}
static void pbm_readpbmrow(FILE *in, bit *row, int w, int format) {
    Pnm p = {.kind = 1, .maximum = 1};
    int byte = 0;
    for (int x = 0; x < w; x++) {
        if (format == 4 && x % 8 == 0)
            byte = getc(in);
        int value = format == 4 ? (byte >> (7 - x % 8)) & 1 : pnm_sample(in, &p);
        if (byte < 0 || value < 0)
            exit(1);
        row[x] = (bit)value;
    }
}
static FILE *pm_openr(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(1);
    }
    return f;
}
static void pm_usage(const char *usage) {
    fprintf(stderr, "pbmtoprt %s\n", usage);
    exit(2);
}
static void pm_close(FILE *file) {
    free(storage);
    fclose(file);
}
