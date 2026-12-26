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
    FILE *stream = tmpfile();
    if (!stream)
        return 6;
    m_termout = stream;
    m_line(1, 2, 3, 4);
    char bits[] = {0x55};
    m_bitload(0, 0, 8, 1, bits);
    if (m_bitc_sendh(2, 2, 8, 1, 0, 0, 0) || m_bitc_sendh(1, 1, 1, 0, 0, 0, 0) != -1)
        return 6;
    if (m_bitc_sendb(bits, 1) || m_bitc_sendb(bits, 4) != -1 || !m_bitc_sent())
        return 7;
    const char expected[] = "\0331,2,3,4l\0338,1,0,0,1,0,1DU\0332,2,0,0,8,1,4DU\0\0\0";
    char output[sizeof expected];
    rewind(stream);
    size_t count = fread(output, 1, sizeof output, stream);
    fclose(stream);
    return count != sizeof expected - 1 || memcmp(output, expected, count);
}
