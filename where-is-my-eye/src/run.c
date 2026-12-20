/* run.c: run another program and wait for it. No shell is used, so names
   can't sneak in extra commands. With -n (dry run) it only shows what it would run. */
// HOW THIS FILE FITS IN: whenever Mask needs another program (btrfs, qemu, guix, tar, curl ...),
// it goes through one of the four helpers here. They all work the same way:
// "fork" makes a copy of mask, the copy turns into the other program ("exec"), and mask waits for it.
// Because the words are handed over one by one (no shell), a save name can't smuggle in a second command.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "mask.h"

// dry_run (-n) and verbose (-v) are switched on in main.c. dry_run makes run()/run_argv() only print.
int dry_run = 0;
int verbose = 0;

/* Print a command the way you'd type it, quoting words with spaces. */
// show(): prints the command. Words with a space get quotes so you can copy and paste the line.
static void show(char *const argv[])
{
    fputs(dry_run ? "would run:" : "running:", stdout);
    for (int i = 0; argv[i]; i++)
        printf(strpbrk(argv[i], " \t") ? " '%s'" : " %s", argv[i]);
    putchar('\n');
    fflush(stdout);
}

/* Run argv[0] with its arguments. Returns 0 when it worked. */
// run_argv(): the core helper. Order: show it (if -n or -v), stop there if -n, otherwise start it and wait.
// The answer is the program's own exit number: 0 means it worked, anything else means it failed.
int run_argv(char *const argv[])
{
    pid_t pid;
    int status;

    if (dry_run || verbose)
        show(argv);
    if (dry_run)
        return 0;

    // fork() splits mask in two. In the copy ("child") pid is 0; in the original ("parent") pid is the child's number.
    // If pid is below 0, the split itself failed (rare: the computer is out of resources).
    pid = fork();
    if (pid < 0)
        return fail("could not start %s", argv[0]);
    // In the child: become the program. If execvp returns at all, the program wasn't found,
    // so the child prints a note and ends with 127 (the usual "command not found" number).
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "mask: %s is not installed\n", argv[0]);
        _exit(127);
    }
    // In the parent: wait for the child to finish, then pass on its exit number.
    // If it was killed instead of ending normally (WIFEXITED is false), count it as a failure (1).
    if (waitpid(pid, &status, 0) < 0)
        return fail("lost track of %s", argv[0]);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* The easy way: run("btrfs", "subvolume", "delete", path, NULL). */
// run(): a shortcut so callers can list the words directly, ending with NULL.
// It copies them into a list (at most 31 words; any more are quietly dropped) and calls run_argv().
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
// run_capture(): like run_argv(), but what the program prints is caught through a "pipe"
// (a one-way tube: the child writes into fd[1], mask reads from fd[0]) and kept in OUT.
// It ignores -n on purpose: it's only used for questions (like "where is the source?"), never for changes.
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
    // Keep reading until the program stops printing or OUT is full (one byte is kept for the end-of-text mark).
    while (n < size - 1 && (got = read(fd[0], out + n, size - 1 - n)) > 0)
        n += (int)got;
    out[n] = '\0';
    close(fd[0]);
    if (waitpid(pid, &status, 0) < 0)
        return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* Run a program and hand each line it prints to EACH, as it comes (for long answers). */
// run_lines(): like run_capture(), but instead of keeping everything, it hands each printed line
// to the function EACH as soon as it arrives. Used for long answers (guix's list of store items,
// btrfs's list of changes). DATA is passed along untouched, for EACH's own use.
// Like run_capture(), it ignores -n.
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
    // fdopen turns the pipe into a normal file so fgets() can read it line by line.
    // Each line has its newline cut off before it's handed over.
    in = fdopen(fd[0], "r");
    while (fgets(line, sizeof line, in)) {
        line[strcspn(line, "\n")] = '\0';
        each(line, data);
    }
    fclose(in);
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
