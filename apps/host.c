// Hand off session authentication and log permissions to the host OS.
#include <unistd.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 1)
        return 2;
    const char *name = strrchr(argv[0], '/');
    name = name ? name + 1 : argv[0];
    if (!strcmp(name, "set_console")) {
#ifdef __APPLE__
        execl("/usr/bin/log", "log", "stream", "--style", "compact", (char *)NULL);
#else
        execlp("journalctl", "journalctl", "--follow", "--no-pager", (char *)NULL);
#endif
    } else {
#ifdef __APPLE__
        execl("/usr/bin/osascript", "osascript", "-e",
              "tell application \"System Events\" to keystroke \"q\" using {control down, "
              "command down}",
              (char *)NULL);
#else
        execlp("loginctl", "loginctl", "lock-session", (char *)NULL);
#endif
    }
    perror(name);
    return 1;
}
