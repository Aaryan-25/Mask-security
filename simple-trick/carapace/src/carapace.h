/* carapace.h: the names every file of Carapace shares.
   Carapace is the door between this computer and Claude: tasks come in (only after your y),
   reports go out. It's kept apart from Mask, which is the map and the saves. */
/* How the files fit together (plain words):
     main.c      reads what you typed and calls cmd_task (task.c) or cmd_report (report.c)
     task.c      downloads Claude's task, shows it, asks you, runs it, then calls report.c to send the result
     report.c    builds a report file and hands it to github.c to upload
     github.c    the only file that talks to GitHub (through the curl program)
     run.c       starts other programs (curl, sha256sum, mask) and waits for them
     settings.c  reads /etc/carapace.conf
     say.c       prints messages and asks yes/no
   This header file is the "list of names" every .c file includes, so they can call each other.
   If you rename something here, you must rename it in the .c file that defines it too, or the build breaks. */
/* The #ifndef / #define / #endif lines stop this file being read twice in one .c file. */
#ifndef CARAPACE_H
#define CARAPACE_H

/* Sizes of text boxes used everywhere: PATH for file paths and web addresses, LINE for one line of text.
   Text longer than these gets cut short (not a crash), because the code uses snprintf/fgets with these sizes. */
#define PATH 4096
#define LINE 1024

/* ---- say.c: talking to the person ---- */
/* "fmt, ..." means these work like printf: a message with %s / %d holes, then the values to fill them. */
void say(const char *fmt, ...);   /* a normal message                    */
void warn(const char *fmt, ...);  /* something to know; work goes on     */
int  fail(const char *fmt, ...);  /* something went wrong; returns 1     */
int  ask(const char *fmt, ...);   /* yes or no; returns 1 for yes        */
extern int yes_to_all;            /* -y: answer yes without asking       */

/* ---- run.c: running other programs (curl, sha256sum, sh) ---- */
/* dry_run: only show commands, never run them. Note: no command-line option sets it at the moment. */
extern int dry_run;
extern int verbose;               /* -v: also show each command it runs  */
/* run:         run("prog", "arg1", "arg2", NULL)  - the list must end with NULL.
   run_argv:    the same, but with the words already in a list.
   run_capture: run it and keep what it printed (used to read curl's answer code, sha256sum's fingerprint).
   run_lines:   run it and handle what it prints one line at a time (not used by any command right now).
   All return the program's exit code: 0 means it worked. */
int run(const char *prog, ...);
int run_argv(char *const argv[]);
int run_capture(char *const argv[], char *out, int size);
int run_lines(char *const argv[], void (*each)(const char *line, void *data), void *data);

/* ---- settings.c: /etc/carapace.conf (or $CARAPACE_CONF) ---- */
/* All settings live in ONE shared box called S (filled by settings_load in settings.c).
   Other files read S.reports and S.github. */
struct settings {
    char reports[LINE];  /* the reports repo, OWNER/NAME (tasks and reports) */
    char github[LINE];   /* GitHub's API address                          */
};
extern struct settings S;
int settings_load(void);
int exists(const char *path);

/* ---- the commands, one file each ---- */
int cmd_task(int argc, char **argv);     /* task.c   */
int cmd_report(int argc, char **argv);   /* report.c */

#endif
