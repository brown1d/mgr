// Map only the two legacy local-mode calls. m_ttyset already clears OPOST.
#include <unistd.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <signal.h>
#include <stdlib.h>
#include <termios.h>
#undef TIOCLGET
#undef TIOCLSET
#undef LLITOUT
#define TIOCLGET 1
#define TIOCLSET 2
#define LLITOUT 1
static int local_mode_call(int fd, int request, int *mode) {
    struct termios t;
    if (tcgetattr(fd, &t))
        return -1;
    if (request == TIOCLGET) {
        *mode = (t.c_oflag & OPOST) ? 0 : LLITOUT;
        return 0;
    }
    if (*mode & LLITOUT)
        t.c_oflag &= ~OPOST;
    return tcsetattr(fd, TCSANOW, &t);
}
#define ioctl local_mode_call
static int launch_engine(void) {
    const char *data = getenv("MGR_DATA");
    if (!data)
        return execlp("python3", "python3", "-I", "-B", "-u", MGR_ENGINE, (char *)0);
    char script[4096];
    if (snprintf(script, sizeof(script), "%s/engine/opponent.py", data) >= (int)sizeof(script))
        return -1;
    return execlp("python3", "python3", "-I", "-B", "-u", script, (char *)0);
}
#define execlp(...) launch_engine()
#define getenv(key) (getenv(key) != NULL)
#define signal(sig, fn) signal(sig, (void (*)(int))(fn))
