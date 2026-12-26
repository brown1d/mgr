#pragma once
#include <stdio.h>

typedef struct {
    int kind, width, height, maximum;
} Pnm;
int pnm_header(FILE *in, Pnm *p);
int pnm_sample(FILE *in, const Pnm *p);
