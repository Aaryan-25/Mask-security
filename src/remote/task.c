/* task.c: run the task Claude prepared, after you've read it and said yes.
   Claude writes it into your reports repo (task/next.sh). This:
     1. downloads it,  2. SHOWS it to you whole,  3. runs it only if you type y,
     4. sends what it printed back as a report.
   mask task         show it, ask, run, send the result
   mask task show    only show it
   mask task yes     run the copy you were just shown (for Lantern, which asks you itself)
   The copy you read is the copy that runs: its fingerprint is checked, so a task that changed
   after you read it never runs. Nothing runs on its own, ever. */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../mask.h"

int gh_work_dir(void);
const char *gh_work(void);
int gh_get(const char *path, const char *file);
int report_send(const char *extra);

/* The task, its fingerprint and its result, in the work folder (/run/mask). */
static char TASK[PATH], SUM[PATH], RESULT[PATH];
static void name_files(void)
{
    snprintf(TASK, sizeof TASK, "%s/task.sh", gh_work());
    snprintf(SUM, sizeof SUM, "%s/task.sum", gh_work());
    snprintf(RESULT, sizeof RESULT, "%s/task-result.txt", gh_work());
}

/* The task's fingerprint (sha256), into OUT. */
static int fingerprint(char *out, int size)
{
    char *argv[] = { "sha256sum", TASK, NULL };
    if (run_capture(argv, out, size))
        return fail("could not take the task's fingerprint");
    out[strcspn(out, " \n")] = '\0';
    return 0;
}

static void show_file(const char *title, const char *path)
{
    char line[LINE];
    int lines = 0;
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) lines++;
    rewind(f);
    printf("================ %s (%d lines) ================\n", title, lines);
    while (fgets(line, sizeof line, f)) fputs(line, stdout);
    printf("================================================\n");
    fclose(f);
}

/* Run the task with sh, everything it prints going to RESULT. Returns its exit code. */
static int run_task(void)
{
    int status;
    pid_t pid = fork();
    if (pid < 0)
        return fail("could not start the task");
    if (pid == 0) {
        FILE *out = freopen(RESULT, "w", stdout);
        if (!out) _exit(126);
        dup2(STDOUT_FILENO, STDERR_FILENO);
        execlp("sh", "sh", TASK, (char *)NULL);
        _exit(127);
    }
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

int cmd_task(int argc, char **argv)
{
    const char *how = argc > 1 ? argv[1] : "";
    char sum[128], again[128] = "", answer[16];
    FILE *f;
    int code;

    if (gh_work_dir())
        return 1;
    name_files();

    if (strcmp(how, "yes") == 0 && exists(TASK) && exists(SUM)) {
        /* Lantern's "Run it": the copy shown a moment ago, not a new download. */
    } else {
        code = gh_get("task/next.sh", TASK);
        if (code != 200) {
            unlink(TASK), unlink(SUM);
            if (code == 0) return fail("couldn't get the task: no internet");
            return code < 0 ? 1 : fail("couldn't get the task (GitHub said %d)", code);
        }
        if (fingerprint(sum, sizeof sum)) return 1;
        f = fopen(SUM, "w");
        if (!f) return fail("could not write %s", SUM);
        fprintf(f, "%s\n", sum);
        fclose(f);

        show_file("Claude's task", TASK);
        if (strcmp(how, "show") == 0)
            return 0;
        if (strcmp(how, "yes") != 0) {
            printf("Run it? Type y and press Enter (anything else = no): ");
            fflush(stdout);
            if (!fgets(answer, sizeof answer, stdin) || strcmp(answer, "y\n") != 0) {
                say("Not run.");
                return 0;
            }
        }
    }

    /* The copy that runs must be the copy that was read. */
    f = fopen(SUM, "r");
    if (!f || !fgets(again, sizeof again, f)) { if (f) fclose(f); return fail("no fingerprint: show the task first"); }
    fclose(f);
    again[strcspn(again, "\n")] = '\0';
    if (fingerprint(sum, sizeof sum) || strcmp(sum, again) != 0) {
        unlink(TASK), unlink(SUM);
        return fail("the task changed since you read it: not run");
    }

    say("Running ...");
    code = run_task();
    unlink(TASK), unlink(SUM);
    f = fopen(RESULT, "a");
    if (f) { fprintf(f, "== exit code: %d\n", code); fclose(f); }
    show_file("What it printed", RESULT);

    say("Sending the result to Claude ...");
    code = report_send(RESULT);
    unlink(RESULT);
    return code;
}
