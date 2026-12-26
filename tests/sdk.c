#include <mgr/blit.h>
#include <mgr/client.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    hfont_raw *raw = hfont_open("roman.s");
    if (!raw || raw->maxchars < 90)
        return 1;
    hfont_scaled *scaled = hfont_scale(raw, 96, 96, 12);
    free(raw);
    if (!scaled)
        return 2;
    free(scaled);
    Bitmap *m = bitmap(33, 7);
    if (!m)
        return 3;
    point(m, 32, 6, 15);
    FILE *file = tmpfile();
    if (!file || !bitmap_write(file, m))
        return 4;
    rewind(file);
    Bitmap *copy = bitmap_read(file);
    fclose(file);
    if (!copy || !pixel(copy, 32, 6) || pixel(copy, 0, 6))
        return 5;
    free(m);
    free(copy);
    m_setup(M_DEBUG);
    m_line(1, 2, 3, 4);
    char bits[] = {0x55};
    m_bitload(0, 0, 8, 1, bits);
    return 0;
}
