#include <stdbool.h>
// Multiple interactive shells on a single MGR connection. Terminal output is
// kept in text mode so a child cannot switch the outer MGR session's window.
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#include <sys/ioctl.h>
#include <termios.h>
#include <fcntl.h>
#include <sys/select.h>
#include <signal.h>
#include <errno.h>
#include "client.h"
enum { LIMIT_SHELLS = 6 };
static volatile sig_atomic_t stop;
static void interrupt(int sig) {
    (void)sig;
    stop = 1;
}
static int windows[LIMIT_SHELLS];
static pid_t children[LIMIT_SHELLS];
static struct {
    int fd;
} channels[LIMIT_SHELLS + 1];

static void drop(int i) {
    if (windows[i]) {
        m_selectwin(0);
        m_destroywin(windows[i]);
        windows[i] = 0;
    }
    if (channels[i + 1].fd >= 0)
        close(channels[i + 1].fd);
    channels[i + 1].fd = -1;
    if (children[i] > 0) {
        if (waitpid(children[i], NULL, WNOHANG) == 0)
            kill(children[i], SIGHUP);
        children[i] = 0;
    }
}

int main(int argc, char **argv) {
    int count = argc == 2 ? atoi(argv[1]) : 2;
    if (argc > 2 || count < 1 || count > LIMIT_SHELLS)
        return 2;
    if (!is_mgr_term() || (m_setup(M_MODEOK | M_FLUSH) & M_DEBUG))
        return 1;
    int fd = fileno(m_termin);
    struct termios cooked;
    if (tcgetattr(fd, &cooked) < 0 || m_ttyset() < 0)
        return 1;
    signal(SIGHUP, interrupt);
    signal(SIGTERM, interrupt);
    signal(SIGINT, interrupt);
    int status = 1, active = 0, live = 0;
    bool prefix = false, focus = false;
    channels[0].fd = fd;
    for (int i = 0; i < count; i++)
        channels[i + 1].fd = -1;
    setvbuf(m_termin, NULL, _IONBF, 0);
    for (int i = 0; i < count; i++) {
        windows[i] = m_makewindow(60 + 55 * i, 60 + 65 * i, 650, 394);
        if (windows[i] <= 0)
            goto done;
        int master = -1;
        struct winsize size = {24, 80, 640, 384};
        pid_t child = forkpty(&master, NULL, &cooked, &size);
        if (!child) {
            setenv("TERM", "dumb", 1);
            const char *shell = getenv("SHELL");
            if (!shell || shell[0] != '/')
                shell = "/bin/sh";
            execl(shell, shell, "-i", (char *)NULL);
            _exit(127);
        }
        if (child < 0)
            goto done;
        children[i] = child;
        live++;
        channels[i + 1].fd = master;
        fcntl(master, F_SETFD, FD_CLOEXEC);
        fcntl(master, F_SETFL, O_NONBLOCK);
    }
    for (int i = 0; i < count; i++) {
        char event[] = {2, '1' + i, 0};
        m_selectwin(windows[i]);
        m_setevent(ACTIVATE, event);
        fprintf(m_termout, "MGR shell %d   Ctrl-A 1-%d switches shells, Ctrl-A q quits\r\n",
                i + 1, count);
    }
    status = 0;
    while (live && !stop) {
        m_flush();
        fd_set ready;
        FD_ZERO(&ready);
        int high = -1;
        for (int i = 0; i <= count; i++) {
            int channel = channels[i].fd;
            if (channel < 0)
                continue;
            if (channel >= FD_SETSIZE) {
                status = 1;
                goto done;
            }
            FD_SET(channel, &ready);
            if (channel > high)
                high = channel;
        }
        struct timeval timeout = {0, 250000};
        int n = select(high + 1, &ready, NULL, NULL, &timeout);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            status = 1;
            break;
        }
        if (FD_ISSET(fd, &ready)) {
            unsigned char buf[256];
            ssize_t got = read(fd, buf, sizeof buf);
            if (got <= 0)
                break;
            for (ssize_t j = 0; j < got; j++) {
                unsigned char c = buf[j];
                if (prefix) {
                    prefix = false;
                    if (c == 'q') {
                        stop = 1;
                        break;
                    }
                    int k = c - '1';
                    if (k >= 0 && k < count && windows[k]) {
                        active = k;
                        m_selectwin(windows[k]);
                        if (!focus) {
                            m_setmode(M_ACTIVATE);
                        }
                        continue;
                    }
                } else if (c == 1 || c == 2) {
                    prefix = true;
                    focus = c == 2;
                    continue;
                }
                if (write(channels[active + 1].fd, &c, 1) != 1) {
                    status = 1;
                    stop = 1;
                    break;
                }
            }
        }
        for (int i = 0; i < count; i++)
            if (channels[i + 1].fd >= 0 && FD_ISSET(channels[i + 1].fd, &ready)) {
                char buf[4096];
                ssize_t got = read(channels[i + 1].fd, buf, sizeof buf);
                if (got < 0 && (errno == EAGAIN || errno == EINTR))
                    continue;
                if (got <= 0) {
                    drop(i);
                    live--;
                    if (live && i == active)
                        while (!windows[active])
                            active = (active + 1) % count;
                    continue;
                }
                m_selectwin(windows[i]);
                for (ssize_t j = 0; j < got; j++)
                    if (buf[j] == 27)
                        buf[j] = '?';
                fwrite(buf, 1, got, m_termout);
            }
    }
done:
    for (int i = 0; i < count; i++)
        drop(i);
    m_selectwin(0);
    m_setmode(M_ACTIVATE);
    m_ttyreset();
    return status;
}
