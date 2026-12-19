/* github.c: the door to your private reports repo (golem-reports), through GitHub's API.
   Tasks come in from task/next.sh; reports go out to reports/NAME.txt.
   The token is kept in /etc/mask/github-token, readable by root only, and is handed to curl
   through a file, never on the command line (where other programs could see it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include "../mask.h"

#define TOKEN "/etc/mask/github-token"

/* Where the header, downloads and the task live for a moment: /run/mask (root only), or $MASK_RUN for tests. */
const char *gh_work(void)
{
    return getenv("MASK_RUN") ? getenv("MASK_RUN") : "/run/mask";
}

int gh_work_dir(void)
{
    mkdir(gh_work(), 0700);
    chmod(gh_work(), 0700);
    return exists(gh_work()) ? 0 : fail("could not make %s (are you root?)", gh_work());
}

/* Write curl's header file: the token, read from TOKEN_FILE (or $MASK_TOKEN, for tests). */
static int header_file(char *out)
{
    const char *file = getenv("MASK_TOKEN") ? getenv("MASK_TOKEN") : TOKEN;
    char token[512] = "";
    FILE *f = fopen(file, "r");

    if (!f || !fgets(token, sizeof token, f)) {
        if (f) fclose(f);
        return fail("no GitHub token yet: run  mask report setup  once");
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
static void url_of(char *out, const char *path)
{
    snprintf(out, PATH, "%s/repos/%s/contents/%s", S.github, S.reports, path);
}

/* Download PATH from the repo into FILE. Returns GitHub's answer code (200 is OK), or 0 with no internet. */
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

/* mask report setup: keep the token (typed without showing it). */
int gh_setup(void)
{
    char token[512] = "";
    FILE *f;

    mkdir("/etc/mask", 0700);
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
    say("saved: now  mask report  and  mask task  can reach %s", S.reports);
    return 0;
}
