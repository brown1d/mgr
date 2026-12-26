// UNIX PC cfont(1) text to MGR font(5). Coordinates follow John R.
// MacMillan's ft2fnt. Use the text interchange format to avoid sys/font.h.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
typedef struct {
    int w, h, x, y, rows;
    char bits[255][255];
} Glyph;
static Glyph glyphs[96];
static int convert(FILE *in) {
    char line[1024], key[24];
    int width = 0, height = 0, baseline = 0, first = 32, seen = 0;
    Glyph *g = NULL;
    while (fgets(line, sizeof line, in)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        int value = 0;
        if (!strncmp(line, "bits", 4)) {
            if (!g || g->rows >= g->h || g->w < 1)
                return 1;
            size_t len = strcspn(line, "\r\n");
            if (len < 4)
                return 1;
            const char *row = line + (len >= (size_t)g->w + 5 ? len - g->w : len > 4 ? 5 : 4);
            for (int i = 0; i < g->w && row[i]; i++)
                g->bits[g->rows][i] = row[i] == '*';
            g->rows++;
            continue;
        }
        if (sscanf(line, "%23s %d", key, &value) != 2 || value < -255 || value > 255)
            return 1;
        if (!strcmp(key, "char")) {
            if (!seen && value < 32)
                first = 0;
            if (value < first || value - first >= 96)
                return 1;
            g = &glyphs[value - first];
            seen++;
        } else if (!strcmp(key, "hs") && value >= 0) {
            if (g)
                g->w = value;
            else
                width = value;
        } else if (!strcmp(key, "vs") && value >= 0) {
            if (g)
                g->h = value;
            else
                height = value;
        } else if (!strcmp(key, "basel"))
            baseline = value;
        else if (g && !strcmp(key, "ha"))
            g->x = value;
        else if (g && !strcmp(key, "va"))
            g->y = value;
        else if (strcmp(key, "hi") && strcmp(key, "vi"))
            return 1;
    }
    if (ferror(in) || !seen || !width || !height || baseline < 0 || baseline > height)
        return 1;
    int left = 0, top = 0;
    for (int i = 0; i < 96; i++) {
        g = &glyphs[i];
        if (g->h != g->rows)
            return 1;
        g->y += baseline;
        if (g->x < left)
            left = g->x;
        if (g->y < top)
            top = g->y;
        if (g->x + g->w > width)
            width = g->x + g->w;
        if (g->y + g->h > height)
            height = g->y + g->h;
    }
    width -= left;
    height -= top;
    if (width > 255 || height > 255)
        return 1;
    uint8_t header[] = {22, width, height, height - baseline + top, 96, 32};
    int stride = width * 12;
    uint8_t *out = calloc(height, stride);
    if (!out)
        return 1;
    for (int i = 0; i < 96; i++) {
        g = &glyphs[i];
        for (int y = 0; y < g->h; y++)
            for (int x = 0; x < g->w; x++)
                if (g->bits[y][x]) {
                    int bit = i * width + g->x - left + x;
                    out[(g->y - top + y) * stride + bit / 8] |= 128 >> (bit % 8);
                }
    }
    int rc = fwrite(header, 1, 6, stdout) != 6 ||
             fwrite(out, stride, height, stdout) != (size_t)height || fflush(stdout);
    free(out);
    return rc;
}
int main(int argc, char **argv) {
    if (argc > 2)
        return 2;
    FILE *in = argc == 2 ? fopen(argv[1], "r") : stdin;
    if (!in) {
        perror(argv[1]);
        return 1;
    }
    int rc = convert(in);
    if (rc)
        fprintf(stderr, "ft2fnt: expected a UNIX PC cfont text export\n");
    if (in != stdin)
        fclose(in);
    return rc;
}
