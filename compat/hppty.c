#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#include <stdlib.h>
#include <unistd.h>

void do_env(char *key, char *value) {
    (void)key;
    setenv("TERM", value, 1);
}

int get_command(char **argv, int *master) {
    const char *shell = getenv("SHELL");
    if (!shell || *shell != '/')
        shell = "/bin/sh";
    struct winsize size = {24, 80, 0, 0};
    pid_t pid = forkpty(master, NULL, NULL, &size);
    if (!pid) {
        if (argv)
            execvp(argv[0], argv);
        else
            execl(shell, shell, "-i", (char *)NULL);
        _exit(127);
    }
    return pid;
}
