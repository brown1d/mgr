#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char *ProgName;

void error(int quit, int code, const char *fmt, ...) {
    if (code < 0)
        code = errno;
    fprintf(stderr, "%s: ", ProgName);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    if (code)
        fprintf(stderr, ": %s", strerror(code));
    fputc('\n', stderr);
    if (quit)
        exit(quit);
}

void panic(const char *fmt, ...) {
    fprintf(stderr, "%s: panic: ", ProgName);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    abort();
}
