/* say.c: every message Mask prints goes through here. */
/* How it fits: every file calls say / warn / fail / ask from here, so all messages look the same.
   (The line above says "Mask" because this file was copied from the Mask project; here it's Carapace.)
   say  -> normal output (stdout).   warn and fail -> error output (stderr), so they show even when
   normal output is sent to a file.  ask -> the yes/no question. */
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "carapace.h"

/* yes_to_all: set by -y in main.c. When it's 1, ask() says yes without asking.
   Note: carapace task does NOT use ask(); it asks with its own code, so -y can never run a task. */
int yes_to_all = 0;

/* A normal message, on its own line. */
/* say: works like printf, then adds a new line and "flushes" (pushes the text out right away,
   so messages appear in order even when mixed with other programs' output). */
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
/* warn: prints "carapace: note: ..." to the error output. Returns nothing; the work carries on. */
void warn(const char *fmt, ...)
{
    va_list ap;
    fputs("carapace: note: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* Something went wrong. Returns 1 so a command can end with: return fail(...); */
/* fail: prints "carapace: ..." to the error output and returns 1, so code can write
   "return fail(...)" to print the problem AND end the command as failed in one go. */
int fail(const char *fmt, ...)
{
    va_list ap;
    fputs("carapace: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    return 1;
}

/* Yes or no. With -y it's always yes; with no keyboard to ask, it's no. */
/* ask: the order of checks matters:
     1. if -y was given, answer yes at once (never even prints the question),
     2. else if nobody is at a keyboard (input comes from a file or pipe), answer NO, because a yes
        must come from a person; it tells you to use -y instead,
     3. else print the question, wait for a line, and say yes only if it starts with y or Y.
   Anything else, or just Enter, is no. Safe default = no. */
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
