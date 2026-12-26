#include "client.h"
int main(void) {
    if (!is_mgr_term() || (m_setup(M_MODEOK | M_FLUSH) & M_DEBUG) || m_ttyset() < 0)
        return 1;
    int status = 0;
    for (unsigned i = 0; i < 256; i++) {
        unsigned r, g, b, max;
        if (m_getpalette(i, &r, &g, &b, &max) < 0) {
            status = 1;
            break;
        }
        m_setcolorrgb(i, max - r, max - g, max - b, max);
    }
    m_ttyreset();
    return status;
}
