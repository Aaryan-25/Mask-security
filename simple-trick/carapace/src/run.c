/* run.c: run another program and wait for it. No shell is used, so names
   can't sneak in extra commands. With -n (dry run) it only shows what it would run. */
/* How it fits: Carapace doesn't do web downloads or fingerprints itself; it runs other programs for that
   (curl, sha256sum, mask). This file is the only place that starts them.
   The trick used everywhere: fork() makes a copy of this program; the copy (the "child") turns itself into
   the other program with execvp(); the original (the "parent") waits for it to finish with waitpid().
   (The "-n" mentioned above doesn't exist as an option in main.c right now, so dry_run is always 0.) */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "carapace.h"

/* dry_run: only print commands. verbose: print each command before running it (-v). */
int dry_run = 0;
int verbose = 0;

/* Print a command the way you'd type it, quoting words with spaces. */
/* show: prints "running:" (or "would run:") then each word. Logic: if a word has a space or tab in it,
   it's printed inside 'quotes', so you can see where one word ends. */
static void show(char *const argv[])
{
    fputs(dry_run ? "would run:" : "running:", stdout);
    for (int i = 0; argv[i]; i++)
        printf(strpbrk(argv[i], " \t") ? " '%s'" : " %s", argv[i]);
    putchar('\n');
    fflush(stdout);
}

/* Run argv[0] with its arguments. Returns 0 when it worked. */
/* run_argv. Order: 1. show it if asked, 2. stop here if dry run, 3. fork, 4. child becomes the program,
   5. parent waits and returns the program's exit code.
   If execvp returns at all, the program wasn't found: the child prints that and quits with 127
   (the usual "not found" number). If the program was killed instead of finishing, the answer is 1 (failed). */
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
    /* pid == 0 means "I am the child copy". Only the child runs this block. */
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "carapace: %s is not installed\n", argv[0]);
        _exit(127);
    }
    /* Parent: wait for the child. WIFEXITED = it finished normally; WEXITSTATUS = its exit code. */
    if (waitpid(pid, &status, 0) < 0)
        return fail("lost track of %s", argv[0]);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* The easy way: run("btrfs", "subvolume", "delete", path, NULL). */
/* run: a shortcut. It collects the words given to it (until NULL) into a list and calls run_argv.
   At most 31 words; more are silently ignored, because the list has room for 32 (last one must be NULL). */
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
/* run_capture. How it keeps the output: it makes a "pipe" (a tube: fd[1] is the writing end, fd[0] the
   reading end). The child plugs its normal output into the writing end (dup2), then becomes the program.
   The parent closes its copy of the writing end (so it can tell when the child is done) and reads from the
   reading end into OUT until it's full or the child stops writing. Then it waits and returns the exit code.
   It ignores dry_run on purpose: task.c and github.c need real answers (fingerprints, GitHub's code). */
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
        fprintf(stderr, "carapace: %s is not installed\n", argv[0]);
        _exit(127);
    }
    close(fd[1]);
    /* Keep reading until OUT is full (leaving room for the end-of-text mark) or there's nothing more.
       read() can return a little at a time, so n keeps count of how much is in OUT so far. */
    while (n < size - 1 && (got = read(fd[0], out + n, size - 1 - n)) > 0)
        n += (int)got;
    out[n] = '\0';
    close(fd[0]);
    if (waitpid(pid, &status, 0) < 0)
        return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* Run a program and hand each line it prints to EACH, as it comes (for long answers). */
/* run_lines: like run_capture, but instead of one box it hands each printed line to the function EACH,
   as it arrives (handy for long output). It also cuts off the newline at the end of each line.
   Nothing in Carapace calls it at the moment; it was kept from Mask. */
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
