#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    int wide, high, stride, depth;
    uint32_t data[];
} Bitmap;
Bitmap *bitmap(int, int);
Bitmap *bitmap_depth(int, int, int);
uint8_t bitmap_value(const Bitmap *, int, int);
void bitmap_put(Bitmap *, int, int, uint8_t);
void bit_blit(Bitmap *, int, int, int, int, int, const Bitmap *, int, int);
void point(Bitmap *, int, int, int);
bool pixel(const Bitmap *, int, int);
void line(Bitmap *, int, int, int, int, int);
void circle(Bitmap *, int, int, int, int);
#include <stdio.h>
Bitmap *bitmap_read(FILE *);
bool bitmap_write(FILE *, const Bitmap *);
void ellipse(Bitmap *, int, int, int, int, int);
void arc(Bitmap *, int, int, int, int, int, int, int);
