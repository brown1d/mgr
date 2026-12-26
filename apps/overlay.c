#include "client.h"
// MGR Modern extension. Mode 17 saves an independent temporary pane layer.
int main(int argc, char **argv) {
    if (argc != 2 || !is_mgr_term())
        return 2;
    m_setup(M_FLUSH);
    if (!strcmp(argv[1], "on")) {
        m_setmode(17);
    } else if (!strcmp(argv[1], "off")) {
        m_clearmode(17);
    } else
        return 2;
    return ferror(m_termout) != 0;
}
