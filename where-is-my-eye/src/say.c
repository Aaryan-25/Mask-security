/* say.c: every message Mask prints goes through here. */
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "mask.h"

int yes_to_all = 0;

/* A normal message, on its own line. */
void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
}

/* Something worth knowing; the work carries on. */
void warn(const char *fmt, ...)
{
    va_list ap;
    fputs("mask: note: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* Something went wrong. Returns 1 so a command can end with: return fail(...); */
int fail(const char *fmt, ...)
{
    va_list ap;
    fputs("mask: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    return 1;
}

/* Yes or no. With -y it's always yes; with no keyboard to ask, it's no. */
int ask(const char *fmt, ...)
{
    va_list ap;
    char answer[16];

    if (yes_to_all)
        return 1;
    if (!isatty(STDIN_FILENO)) {
        fail("needs a yes: run it again with -y");
        return 0;
    }
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fputs(" [y/N] ", stdout);
    fflush(stdout);
    if (!fgets(answer, sizeof answer, stdin))
        return 0;
    return answer[0] == 'y' || answer[0] == 'Y';
}
