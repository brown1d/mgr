#include "client.h"

// Historical entry point for a one-bit, byte-aligned raster sent to the window.
void m_bitload(int x, int y, int w, int h, char *data) {
    if (!data || !m_termout || w < 1 || h < 1 || w > 2048 || h > 2048)
        return;
    int count = ((w + 7) / 8) * h;
    m_bitld(w, h, x, y, count);
    fwrite(data, 1, (size_t)count, m_termout);
    m_flush();
}
