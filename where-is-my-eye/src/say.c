/* say.c: every message Mask prints goes through here. */
// HOW THIS FILE FITS IN: all printing to the person goes through these four helpers,
// so every message looks the same. Normal messages go to the screen (stdout);
// notes and errors go to the error stream (stderr) so they don't mix with data other programs read.
// The "..." in each function means "a message pattern plus values", like printf.
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "mask.h"

// yes_to_all is set to 1 by the -y switch in main.c; ask() then never stops to ask.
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
    // If there's no keyboard (mask was started by a script or Lantern), we can't ask,
    // so the safe answer is "no", and we tell the person to use -y if they really mean yes.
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
    // Only an answer starting with y or Y counts as yes; Enter alone, or anything else, is no.
    return answer[0] == 'y' || answer[0] == 'Y';
}
