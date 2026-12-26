// P1-P6 stream filters. Pass arguments directly, with %d replaced by the page.
#include "pnm.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

static int page(FILE *output, const Pnm *p) {
    int kind = (p->kind - 1) % 3 + 4;
    fprintf(output, "P%d\n%d %d\n", kind, p->width, p->height);
    if (kind != 4)
        fprintf(output, "%d\n", p->maximum);
    for (int y = 0; y < p->height; y++) {
        int count = kind == 6 ? 3 * p->width : p->width;
        if (p->kind == 4)
            count = (count + 7) / 8;
        unsigned byte = 0;
        for (int i = 0; i < count; i++) {
            int v = p->kind == 4 ? getchar() : pnm_sample(stdin, p);
            if (v < 0)
                return 1;
            if (p->kind == 1) {
                byte |= (unsigned)v << (7 - i % 8);
                if (i % 8 != 7 && i + 1 < count)
                    continue;
                v = (int)byte;
                byte = 0;
            }
            if (p->maximum > 255)
                putc(v >> 8, output);
            if (putc(v & 255, output) == EOF)
                return 1;
        }
    }
    return fflush(output) != 0;
}
int main(int argc, char **argv) {
    int verbose = argc > 1 && !strcmp(argv[1], "-v"), first = 1 + verbose;
    Pnm p;
    int status;
    for (int n = 1; (status = pnm_header(stdin, &p)) > 0; n++) {
#ifdef PBM_ONLY
        if (p.kind != 1 && p.kind != 4)
            return 1;
#endif
        if (verbose)
            fprintf(stderr, "page %d: %d x %d\n", n, p.width, p.height);
        if (first == argc) {
            if (page(stdout, &p))
                return 1;
            continue;
        }
        int pipefd[2];
        if (pipe(pipefd))
            return 1;
        pid_t child = fork();
        if (child < 0)
            return 1;
        if (!child) {
            close(pipefd[1]);
            if (dup2(pipefd[0], 0) < 0)
                _exit(1);
            close(pipefd[0]);
            for (int i = first; i < argc; i++) {
                char *mark = strstr(argv[i], "%d");
                if (!mark)
                    continue;
                size_t cap = strlen(argv[i]) + 16;
                char *arg = malloc(cap);
                if (!arg)
                    _exit(1);
                *mark = 0;
                snprintf(arg, cap, "%s%d%s", argv[i], n, mark + 2);
                argv[i] = arg;
            }
            execvp(argv[first], argv + first);
            _exit(127);
        }
        close(pipefd[0]);
        FILE *out = fdopen(pipefd[1], "wb");
        if (!out)
            return 1;
        int failed = page(out, &p);
        if (fclose(out))
            failed = 1;
        int exitcode;
        if (waitpid(child, &exitcode, 0) != child || !WIFEXITED(exitcode) ||
            WEXITSTATUS(exitcode) || failed)
            return 1;
    }
    return status < 0;
}
