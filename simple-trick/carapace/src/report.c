/* report.c: send a report to your reports repo, so Claude can read what happened.
     carapace report setup     keep your GitHub token (once)
     carapace report           send a short report about this computer
     carapace report FILE      the same, with FILE added at the end (carapace task uses this)
   A report has: when, this computer's name and kernel, your saves, and FILE. Nothing from your home. */
#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include "carapace.h"

/* These live in github.c; listing them here lets this file call them. */
int gh_setup(void);
int gh_work_dir(void);
const char *gh_work(void);
int gh_put(const char *path, const char *file, const char *message);

/* Copy the file at FROM to the end of OUT. */
/* add_file: copy a file into the report, line by line. If it can't be read, the report says so
   instead of stopping, so a report is still sent. */
static void add_file(FILE *out, const char *from)
{
    char line[LINE];
    FILE *in = fopen(from, "r");
    if (!in) {
        fprintf(out, "(could not read %s)\n", from);
        return;
    }
    while (fgets(line, sizeof line, in))
        fputs(line, out);
    fclose(in);
}

/* Send FILE (or nothing extra) as a report. Used by carapace task too. */
/* report_send: build a report and upload it. EXTRA is a file to add at the end, or NULL for none.
   Order:
     1. make sure the work folder exists,
     2. make the report's NAME from the date-time and this computer's name (e.g. 2026-12-21_05-20-00_golem),
     3. write the report file: title, kernel, Mask's saves, then EXTRA,
     4. upload it as reports/NAME.txt, delete the local copy,
     5. say whether GitHub accepted it.
   Note: two reports in the same second get the same NAME; real GitHub would refuse the second one. */
int report_send(const char *extra)
{
    char name[128], when[32], path[PATH], body[PATH], message[160], host[64] = "computer";
    struct utsname u;
    time_t now = time(NULL);
    FILE *out;
    int code;

    if (gh_work_dir())
        return 1;
    /* host starts as "computer", so if gethostname fails the name is still usable. size-1 keeps the
       last byte as the end-of-text mark. */
    gethostname(host, sizeof host - 1);
    strftime(when, sizeof when, "%Y-%m-%d_%H-%M-%S", localtime(&now));
    snprintf(name, sizeof name, "%s_%s", when, host);

    /* The report, written first to a file. */
    snprintf(body, sizeof body, "%s/report.txt", gh_work());
    out = fopen(body, "w");
    if (!out)
        return fail("could not write the report");
    fprintf(out, "== Carapace report: %s\n", name);
    if (uname(&u) == 0)
        fprintf(out, "== Kernel: %s %s %s\n", u.sysname, u.release, u.machine);
    /* fflush: push what's written so far into the file NOW, because "mask list" below writes into
       the same file from another program, and the order must stay right. */
    fflush(out);
    /* This block borrows the normal output (stdout):
         1. keep a copy of where stdout goes now (keep = dup),
         2. point stdout at the report file (dup2),
         3. run "mask list"; its output lands in the report. If it fails or isn't installed, write a note,
         4. put stdout back where it was (dup2 keep), close the spare copy.
       If step 4 were removed, everything printed afterwards would go into the report instead of your screen.
       (With -v, the "running: mask list" line also lands in the report, since stdout points there.) */
    {
        /* Mask's saves, if Mask is here: mask list, into the report */
        char *list_argv[] = { "mask", "list", NULL };
        int keep = dup(STDOUT_FILENO);
        fprintf(out, "== Saves (mask list)\n");
        fflush(out);
        dup2(fileno(out), STDOUT_FILENO);
        if (run_argv(list_argv) != 0)
            printf("(Mask isn't here, or has no saves)\n");
        fflush(stdout);
        dup2(keep, STDOUT_FILENO);
        close(keep);
    }
    /* EXTRA: if its name contains "task-result" (from carapace task), call it "The task's result";
       otherwise use the file's own name as its title. */
    if (extra) {
        fprintf(out, "== %s\n", strstr(extra, "task-result") ? "The task's result" : extra);
        add_file(out, extra);
    }
    fclose(out);

    /* Upload. Logic of the answer: 201 (created) or 200 = sent; 0 = no internet;
       -1 = no token (github.c already explained), just fail; anything else = show GitHub's number. */
    /* Up it goes, as reports/NAME.txt. */
    snprintf(path, sizeof path, "reports/%s.txt", name);
    snprintf(message, sizeof message, "report %s", name);
    code = gh_put(path, body, message);
    unlink(body);
    if (code == 201 || code == 200) {
        say("sent: %s (in %s)", path, S.reports);
        return 0;
    }
    if (code == 0)
        return fail("couldn't send the report: no internet");
    return code < 0 ? 1 : fail("couldn't send the report (GitHub said %d)", code);
}

/* cmd_report: "carapace report setup" saves the token (github.c); anything else sends a report,
   with the word after "report" (if any) taken as the file to add. */
int cmd_report(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "setup") == 0)
        return gh_setup();
    return report_send(argc > 1 ? argv[1] : NULL);
}
