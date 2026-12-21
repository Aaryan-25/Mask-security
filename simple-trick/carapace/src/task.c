/* task.c: run the task Claude prepared, after you've read it and said yes.
   Claude writes it into your reports repo (task/next.sh). This:
     1. downloads it,  2. SHOWS it to you whole,  3. runs it only if you type y,
     4. sends what it printed back as a report.
   carapace task         show it, ask, run, send the result
   carapace task show    only show it
   carapace task yes     run the copy you were just shown (for Lantern, which asks you itself)
   The copy you read is the copy that runs: its fingerprint is checked, so a task that changed
   after you read it never runs. Nothing runs on its own, ever. */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "carapace.h"

/* These functions live in github.c and report.c; listing them here lets this file call them. */
int gh_work_dir(void);
const char *gh_work(void);
int gh_get(const char *path, const char *file);
int report_send(const char *extra);

/* name_files: work out the three file names inside the work folder. Must be called (after gh_work_dir)
   before anything else in this file, because every step uses TASK, SUM or RESULT.
     TASK   = the downloaded task script
     SUM    = its fingerprint, saved at the moment you were shown it
     RESULT = everything the task printed */
/* The task, its fingerprint and its result, in the work folder (/run/carapace). */
static char TASK[PATH], SUM[PATH], RESULT[PATH];
static void name_files(void)
{
    snprintf(TASK, sizeof TASK, "%s/task.sh", gh_work());
    snprintf(SUM, sizeof SUM, "%s/task.sum", gh_work());
    snprintf(RESULT, sizeof RESULT, "%s/task-result.txt", gh_work());
}

/* The task's fingerprint (sha256), into OUT. */
/* fingerprint: run  sha256sum TASK  and keep only the first word of its answer (the 64-letter fingerprint).
   The same file always gives the same fingerprint; change even one letter and it's completely different.
   That's how the code knows the task you read is the task that runs. */
static int fingerprint(char *out, int size)
{
    char *argv[] = { "sha256sum", TASK, NULL };
    if (run_capture(argv, out, size))
        return fail("could not take the task's fingerprint");
    out[strcspn(out, " \n")] = '\0';
    return 0;
}

/* show_file: print a file between ==== lines, with a title and line count.
   Logic: read it once just to count lines, rewind to the start, then read it again to print it.
   If the file can't be opened, it prints nothing.
   (A line longer than LINE letters is counted as 2 lines, so the count can be slightly high.) */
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
/* run_task. The child copy: sends its normal output into RESULT (freopen), sends its error output to
   the same place (dup2), then becomes  sh TASK. If RESULT can't be opened, it quits with 126.
   The parent waits and returns the task's exit code (or 1 if the task was killed). */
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

/* cmd_task: the whole "carapace task" command. HOW is the word after "task": "", "show" or "yes".
   Order:
     A. make the work folder and name the files,
     B. get the task: either reuse the copy just shown ("yes" with files left from "show"),
        or download it fresh, save its fingerprint, show it, and (unless "yes") ask you,
     C. check the fingerprint again: the file about to run must match what was shown,
     D. run it, delete the task files, add the exit code to the result, show the result,
     E. send the result to GitHub as a report, delete it, and return the report's success/failure. */
int cmd_task(int argc, char **argv)
{
    const char *how = argc > 1 ? argv[1] : "";
    char sum[128], again[128] = "", answer[16];
    FILE *f;
    int code;

    /* Step A. */
    if (gh_work_dir())
        return 1;
    name_files();

    /* Step B. Logic: if HOW is "yes" AND both the task and its fingerprint are still in the work folder
       (left there by a "carapace task show"), reuse them: nothing is downloaded, so nothing new can sneak in.
       Otherwise, download. */
    if (strcmp(how, "yes") == 0 && exists(TASK) && exists(SUM)) {
        /* Lantern's "Run it": the copy shown a moment ago, not a new download. */
    } else {
        /* Download task/next.sh. If GitHub didn't answer 200 (OK), delete any half-files and stop:
             code 0  -> no internet,
             code -1 -> no token (github.c already said so), just return failure,
             other   -> show GitHub's number (404 = there's no task waiting, 401 = bad token). */
        code = gh_get("task/next.sh", TASK);
        if (code != 200) {
            unlink(TASK), unlink(SUM);
            if (code == 0) return fail("couldn't get the task: no internet");
            return code < 0 ? 1 : fail("couldn't get the task (GitHub said %d)", code);
        }
        /* Save the fingerprint of what was just downloaded, right now, before you see it. */
        if (fingerprint(sum, sizeof sum)) return 1;
        f = fopen(SUM, "w");
        if (!f) return fail("could not write %s", SUM);
        fprintf(f, "%s\n", sum);
        fclose(f);

        /* Show the WHOLE task. "show" stops here (files stay, so "yes" can run this exact copy later). */
        show_file("Claude's task", TASK);
        if (strcmp(how, "show") == 0)
            return 0;
        /* Ask (unless HOW is "yes"). Only exactly "y" then Enter counts; anything else (even "Y" or "yes")
           is a no. It reads the keyboard directly and ignores -y, so -y can never run a task.
           If HOW is "yes" but there was no shown copy, this is a FRESH download nobody has read yet: it is shown
           and kept (so "yes" can run it next time), but not run now. Nothing runs that wasn't shown first. */
        if (strcmp(how, "yes") == 0) {
            say("This task is new: read it above, then run it with  carapace task yes  (or Run it in Lantern).");
            return 0;
        }
        {
            printf("Run it? Type y and press Enter (anything else = no): ");
            fflush(stdout);
            if (!fgets(answer, sizeof answer, stdin) || strcmp(answer, "y\n") != 0) {
                say("Not run.");
                return 0;
            }
        }
    }

    /* Step C. Read back the fingerprint saved in step B. If it's missing, stop: you must be shown it first.
       Then take the fingerprint of TASK again. If it differs (the file was changed after you read it),
       delete both files and refuse. This is the safety lock: don't remove it. */
    /* The copy that runs must be the copy that was read. */
    f = fopen(SUM, "r");
    if (!f || !fgets(again, sizeof again, f)) { if (f) fclose(f); return fail("no fingerprint: show the task first"); }
    fclose(f);
    again[strcspn(again, "\n")] = '\0';
    if (fingerprint(sum, sizeof sum) || strcmp(sum, again) != 0) {
        unlink(TASK), unlink(SUM);
        return fail("the task changed since you read it: not run");
    }

    /* Step D. The task files are deleted after running, so the same task can never run twice by accident.
       The exit code (0 = the task said it worked) is added at the end of the result for Claude to see. */
    say("Running ...");
    code = run_task();
    unlink(TASK), unlink(SUM);
    f = fopen(RESULT, "a");
    if (f) { fprintf(f, "== exit code: %d\n", code); fclose(f); }
    show_file("What it printed", RESULT);

    /* Step E. report.c builds the report around RESULT and uploads it. The result file is then deleted.
       The command's success depends on the upload, not on whether the task itself worked. */
    say("Sending the result to Claude ...");
    code = report_send(RESULT);
    unlink(RESULT);
    return code;
}
