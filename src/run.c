/* run.c: run another program and wait for it. No shell is used, so names
   can't sneak in extra commands. With -n (dry run) it only shows what it would run. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mask.h"

int dry_run = 0;

/* Print a command the way you'd type it, quoting words with spaces. */
static void show(char *const argv[])
{
    fputs(dry_run ? "would run:" : "running:", stdout);
    for (int i = 0; argv[i]; i++)
        printf(strpbrk(argv[i], " \t") ? " '%s'" : " %s", argv[i]);
    putchar('\n');
    fflush(stdout);
}

/* Run argv[0] with its arguments. Returns 0 when it worked. */
int run_argv(char *const argv[])
{
    pid_t pid;
    int status;

    show(argv);
    if (dry_run)
        return 0;

    pid = fork();
    if (pid < 0)
        return fail("could not start %s", argv[0]);
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "mask: %s is not installed\n", argv[0]);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0)
        return fail("lost track of %s", argv[0]);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* The easy way: run("btrfs", "subvolume", "delete", path, NULL). */
int run(const char *prog, ...)
{
    char *argv[32];
    int n = 0;
    va_list ap;

    argv[n++] = (char *)prog;
    va_start(ap, prog);
    while (n < 31 && (argv[n] = va_arg(ap, char *)) != NULL)
        n++;
    va_end(ap);
    argv[n] = NULL;
    return run_argv(argv);
}
