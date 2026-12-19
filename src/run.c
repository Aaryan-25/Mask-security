/* run.c: run another program and wait for it. No shell is used, so names
   can't sneak in extra commands. With -n (dry run) it only shows what it would run. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mask.h"

int dry_run = 0;
int verbose = 0;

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

    if (dry_run || verbose)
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

/* Run a program and keep what it prints (up to SIZE-1 bytes) in OUT. Not shown, not dry-run:
   it's only used to ask questions (like where a source is), never to change anything. */
int run_capture(char *const argv[], char *out, int size)
{
    int fd[2], status, n = 0;
    ssize_t got;
    pid_t pid;

    out[0] = '\0';
    if (pipe(fd) != 0)
        return fail("could not start %s", argv[0]);
    pid = fork();
    if (pid < 0)
        return fail("could not start %s", argv[0]);
    if (pid == 0) {
        dup2(fd[1], STDOUT_FILENO);
        close(fd[0]);
        close(fd[1]);
        execvp(argv[0], argv);
        fprintf(stderr, "mask: %s is not installed\n", argv[0]);
        _exit(127);
    }
    close(fd[1]);
    while (n < size - 1 && (got = read(fd[0], out + n, size - 1 - n)) > 0)
        n += (int)got;
    out[n] = '\0';
    close(fd[0]);
    if (waitpid(pid, &status, 0) < 0)
        return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* Run a program and hand each line it prints to EACH, as it comes (for long answers). */
int run_lines(char *const argv[], void (*each)(const char *line, void *data), void *data)
{
    char line[PATH * 2];
    int fd[2], status;
    pid_t pid;
    FILE *in;

    if (pipe(fd) != 0 || (pid = fork()) < 0)
        return fail("could not start %s", argv[0]);
    if (pid == 0) {
        dup2(fd[1], STDOUT_FILENO);
        close(fd[0]);
        close(fd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fd[1]);
    in = fdopen(fd[0], "r");
    while (fgets(line, sizeof line, in)) {
        line[strcspn(line, "\n")] = '\0';
        each(line, data);
    }
    fclose(in);
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
