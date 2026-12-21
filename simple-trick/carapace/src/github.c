/* github.c: the door to your private reports repo (golem-reports), through GitHub's API.
   Tasks come in from task/next.sh; reports go out to reports/NAME.txt.
   The token is kept in /etc/carapace/github-token, readable by root only, and is handed to curl
   through a file, never on the command line (where other programs could see it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include "carapace.h"

/* How it fits: task.c uses gh_get (download the task); report.c uses gh_put (upload a report) and
   gh_setup (save the token). Every GitHub request follows the same order:
     1. write a small "header" file holding the token (header_file),
     2. run curl, pointing it at that file with  -H @file,
     3. delete the header file at once,
     4. return GitHub's answer code (200 = OK, 201 = created, 401 = bad token, 404 = not there, 0 = no internet).
   TOKEN is where the token is kept for good. */
#define TOKEN "/etc/carapace/github-token"

/* Where the header, downloads and the task live for a moment: /run/carapace (root only), or $CARAPACE_RUN for tests. */
/* gh_work: the name of the short-term work folder. Logic: if $CARAPACE_RUN is set (tests), use it,
   else /run/carapace. /run is emptied on every restart, so nothing here lasts past a reboot. */
const char *gh_work(void)
{
    return getenv("CARAPACE_RUN") ? getenv("CARAPACE_RUN") : "/run/carapace";
}

/* gh_work_dir: make sure the work folder exists and only root can open it (0700 = owner only).
   mkdir fails quietly if it already exists, so chmod is done anyway to fix its permissions.
   Then: if the folder is there, return 0 (good); if not (usually: not root), print why and return 1.
   Every command calls this first, because the token and the task are written into this folder. */
int gh_work_dir(void)
{
    mkdir(gh_work(), 0700);
    chmod(gh_work(), 0700);
    return exists(gh_work()) ? 0 : fail("could not make %s (are you root?)", gh_work());
}

/* Write curl's header file: the token, read from TOKEN_FILE (or $CARAPACE_TOKEN, for tests). */
/* header_file. Order: 1. pick the token file ($CARAPACE_TOKEN for tests, else TOKEN),
   2. read its first line; if the file or the line is missing, tell you to run setup, and stop,
   3. cut off the newline, 4. write "Authorization: Bearer TOKEN" (and the GitHub API version) into
   WORK/header, with umask 077 so only root can read the new file. OUT gets the header file's name.
   Why a file: words on a command line can be seen by any program on the computer; a file can't. */
static int header_file(char *out)
{
    const char *file = getenv("CARAPACE_TOKEN") ? getenv("CARAPACE_TOKEN") : TOKEN;
    char token[512] = "";
    FILE *f = fopen(file, "r");

    if (!f || !fgets(token, sizeof token, f)) {
        if (f) fclose(f);
        return fail("no GitHub token yet: run  carapace report setup  once");
    }
    fclose(f);
    token[strcspn(token, "\r\n")] = '\0';

    snprintf(out, PATH, "%s/header", gh_work());
    umask(077);
    f = fopen(out, "w");
    if (!f)
        return fail("could not write %s", out);
    fprintf(f, "Authorization: Bearer %s\nX-GitHub-Api-Version: 2022-11-28\n", token);
    fclose(f);
    return 0;
}

/* https://api.github.com/repos/OWNER/REPO/contents/PATH */
/* url_of: build the web address of one file in the reports repo, from the settings (S.github, S.reports).
   Change the format here and every download and upload goes somewhere else. */
static void url_of(char *out, const char *path)
{
    snprintf(out, PATH, "%s/repos/%s/contents/%s", S.github, S.reports, path);
}

/* Download PATH from the repo into FILE. Returns GitHub's answer code (200 is OK), or 0 with no internet. */
/* gh_get. curl's options, in plain words:
     -s           quiet (no progress bar)
     -o FILE      save what GitHub sends into FILE
     -w %{http_code}  after it's done, print only GitHub's answer code (this is what run_capture keeps)
     -H @header   add the lines from the header file (the token)
     Accept: ...raw   ask for the file's plain contents, not GitHub's wrapped JSON version
   Returns -1 if there's no token (header_file already printed why).
   With no internet, curl prints 000, which atoi turns into 0, which callers read as "no internet".
   Note: if GitHub says 404 or 401, FILE holds GitHub's error text instead; callers must check the code. */
int gh_get(const char *path, const char *file)
{
    char header[PATH], url[PATH], at[PATH + 2], code[16];
    if (header_file(header))
        return -1;
    url_of(url, path);
    snprintf(at, sizeof at, "@%s", header);
    char *argv[] = { "curl", "-s", "-o", (char *)file, "-w", "%{http_code}", "-H", at,
                     "-H", "Accept: application/vnd.github.raw", url, NULL };
    run_capture(argv, code, sizeof code);
    unlink(header);
    return atoi(code);
}

/* The standard base64 of a file's bytes, written to OUT. */
/* base64: GitHub wants uploaded files written as base64 (only letters, digits, + and /), so any file,
   even with odd characters, fits safely inside the JSON text.
   Logic: read 3 bytes at a time (24 bits), split them into four 6-bit pieces, and print the letter for each.
   If the file ends with only 1 or 2 bytes left, the missing pieces are written as "=" (padding). */
static void base64(FILE *in, FILE *out)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char b[3];
    size_t n;
    while ((n = fread(b, 1, 3, in)) > 0) {
        unsigned v = b[0] << 16 | (n > 1 ? b[1] << 8 : 0) | (n > 2 ? b[2] : 0);
        fputc(abc[v >> 18 & 63], out);
        fputc(abc[v >> 12 & 63], out);
        fputc(n > 1 ? abc[v >> 6 & 63] : '=', out);
        fputc(n > 2 ? abc[v & 63] : '=', out);
    }
}

/* Put FILE into the repo at PATH, as a new file. Returns GitHub's answer code (201 is made). */
/* gh_put: upload FILE into the repo at PATH. Order:
     1. make the header file (token),
     2. write the request body WORK/upload.json:  {"message":"...","content":"BASE64 OF FILE"},
     3. run curl with -X PUT (= "create this file") and --data @upload.json,
     4. delete the header and the body file, return GitHub's code (201 = made).
   If FILE or the body can't be opened, it cleans up (closes what opened, deletes the header) and fails.
   Note: it never sends a "sha", so it can only make NEW files; uploading to a name that already exists
   is refused by real GitHub. That's why reports have the date and time in their names. */
int gh_put(const char *path, const char *file, const char *message)
{
    char header[PATH], url[PATH], at[PATH + 2], body[PATH], data[PATH + 2], code[16];
    FILE *in, *out;

    if (header_file(header))
        return -1;
    snprintf(body, sizeof body, "%s/upload.json", gh_work());
    in = fopen(file, "rb");
    out = fopen(body, "w");
    if (!in || !out) {
        if (in) fclose(in);
        if (out) fclose(out);
        unlink(header);
        return fail("could not read %s", file);
    }
    /* MESSAGE goes in as-is, with no escaping, so it must never contain a " or \ (report.c only sends
       "report DATE_HOST", so that's fine today). */
    fprintf(out, "{\"message\":\"%s\",\"content\":\"", message);   /* message: Mask's own words, no quotes */
    base64(in, out);
    fputs("\"}", out);
    fclose(in);
    fclose(out);

    url_of(url, path);
    snprintf(at, sizeof at, "@%s", header);
    snprintf(data, sizeof data, "@%s", body);
    char *argv[] = { "curl", "-s", "-o", "/dev/null", "-w", "%{http_code}", "-X", "PUT", "-H", at,
                     "--data", data, url, NULL };
    run_capture(argv, code, sizeof code);
    unlink(header);
    unlink(body);
    return atoi(code);
}

/* carapace report setup: keep the token (typed without showing it). */
/* gh_setup (carapace report setup). Order:
     1. make /etc/carapace (owner only),
     2. ask for the token; if a keyboard is attached, switch off "echo" so the token isn't shown while typed,
        then switch it back on right after (even if nothing was typed),
     3. cut the newline; if nothing was typed, save nothing,
     4. write the token to TOKEN with owner-only permissions (umask 077, then chmod 600 to be sure).
   Note: unlike header_file, this always writes the real TOKEN path ($CARAPACE_TOKEN is not used here). */
int gh_setup(void)
{
    char token[512] = "";
    FILE *f;

    mkdir("/etc/carapace", 0700);
    printf("Paste your GitHub token (for the reports repo), then press Enter: ");
    fflush(stdout);
    struct termios was, quiet;
    int tty = tcgetattr(STDIN_FILENO, &was) == 0;
    if (tty) { quiet = was; quiet.c_lflag &= ~ECHO; tcsetattr(STDIN_FILENO, TCSANOW, &quiet); }   /* don't show it */
    if (!fgets(token, sizeof token, stdin)) token[0] = '\0';
    if (tty) tcsetattr(STDIN_FILENO, TCSANOW, &was);
    putchar('\n');
    token[strcspn(token, "\r\n")] = '\0';
    if (!token[0])
        return fail("no token typed: nothing saved");

    umask(077);
    f = fopen(TOKEN, "w");
    if (!f)
        return fail("could not save it in %s (are you root?)", TOKEN);
    fprintf(f, "%s\n", token);
    fclose(f);
    chmod(TOKEN, 0600);
    say("saved: now  carapace report  and  carapace task  can reach %s", S.reports);
    return 0;
}
