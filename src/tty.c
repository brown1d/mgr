// POSIX terminal transport for libmgr. Preserve the original public globals.
#include "client.h"
#include <termios.h>
#include <fcntl.h>
#include <errno.h>
static struct termios modes[TTYMAX];
static unsigned depth;
static FILE *input, *output;

static FILE *terminal(const char *path, const char *mode) {
    FILE *fp = fopen(path, mode);
    // Sandboxed shells can have an inherited controlling PTY but no access
    // to /dev/tty. Keep stdin and stdout available for pipelines.
    if (!fp && isatty(STDERR_FILENO)) {
        int fd = dup(STDERR_FILENO);
        if (fd >= 0 && !(fp = fdopen(fd, mode)))
            close(fd);
    }
    if (fp)
        fcntl(fileno(fp), F_SETFD, FD_CLOEXEC);
    return fp;
}
int m_setup(int flags) {
    if (!(flags & M_DEBUG)) {
        if (!input)
            input = terminal(M_DEVICEIN, "r");
        if (!output)
            output = terminal(M_DEVICEOUT, "w");
        if (!input || !output)
            flags |= M_DEBUG;
    }
    m_termin = flags & M_DEBUG ? stdin : input;
    m_termout = flags & M_DEBUG ? stdout : output;
    return m_flags = flags;
}
int m_ttyset(void) {
    if (depth >= TTYMAX) {
        errno = EOVERFLOW;
        return -1;
    }
    if (!m_termout) {
        errno = EBADF;
        return -1;
    }
    m_flush();
    int fd = fileno(m_termout);
    if (tcgetattr(fd, &modes[depth]) < 0)
        return -1;
    struct termios raw = modes[depth];
    raw.c_iflag = raw.c_oflag = raw.c_lflag = 0;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSADRAIN, &raw) < 0)
        return -1;
    depth++;
    return 0;
}
void m_ttyreset(void) {
    if (depth && m_termout) {
        m_flush();
        tcsetattr(fileno(m_termout), TCSADRAIN, &modes[--depth]);
    }
}
