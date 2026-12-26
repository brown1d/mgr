#include "client.h"
#include <errno.h>
#include <stdbool.h>

// Public transfer contract from Vincent Broman's m_bitc_send.c. Keep binary
// payloads on the existing terminal, including through a sandbox or remote PTY.
static size_t remaining;
static bool active, raw, failed;

int m_bitc_sendh(int w, int h, int depth, int to, int x, int y, int temporary) {
    (void)temporary;
    if (active) {
        errno = EBUSY;
        return -1;
    }
    if (!m_termout || w < 1 || w > 2048 || h < 1 || h > 2048 ||
        (depth != 1 && depth != 8) || to < 0 || to > 50 || x < 0 || y < 0) {
        errno = EINVAL;
        return -1;
    }
    raw = isatty(fileno(m_termout));
    if (raw && m_ttyset() < 0)
        return -1;
    active = true;
    remaining = (size_t)((w * depth + 7) / 8) * h;
    m_bitcldto(w, h, x, y, depth, to, (int)remaining);
    failed = ferror(m_termout) != 0;
    if (failed) {
        m_bitc_sent();
        return -1;
    }
    return 0;
}

int m_bitc_sendb(char *data, size_t length) {
    if (!active || (!data && length) || length > remaining) {
        errno = EINVAL;
        return -1;
    }
    if (length) {
        size_t written = fwrite(data, 1, length, m_termout);
        remaining -= written;
        if (written != length)
            failed = true;
    }
    return failed ? -1 : 0;
}

int m_bitc_sent(void) {
    if (!active) {
        errno = EBADF;
        return 0;
    }
    // A short client write still has to finish the declared frame, otherwise
    // the server would consume the next shell prompt as bitmap data.
    static char zeros[4096];
    while (remaining && !failed)
        m_bitc_sendb(zeros, remaining < sizeof zeros ? remaining : sizeof zeros);
    if (fflush(m_termout))
        failed = true;
    if (raw)
        m_ttyreset();
    active = false;
    return !failed;
}

void m_bitload(int x, int y, int w, int h, char *data) {
    if (data && m_bitc_sendh(w, h, 1, 0, x, y, 0) == 0) {
        m_bitc_sendb(data, remaining);
        m_bitc_sent();
    }
}
