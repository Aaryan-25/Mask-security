/* source.c: fetch the source code of the Guix program a file belongs to, ready to read.
   Asks Guix for that exact version's source; a packed source is unpacked once into
   ~/.cache/mask/source/NAME-VERSION. The last line printed is the folder (Needle opens it). */
#define _XOPEN_SOURCE 700
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

/* ---- lines of code: counted once, kept in ~/.cache/mask/lines/NAME-VERSION ---- */
static long long counted;
static int count_file(const char *path, const struct stat *st, int kind, struct FTW *ftw)
{
    char buf[65536];
    size_t n, i;
    long long lines = 0;
    int text = 1;
    FILE *f;
    (void)st, (void)ftw;

    if (kind != FTW_F || !(f = fopen(path, "rb")))
        return 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0 && text)
        for (i = 0; i < n; i++) {
            if (buf[i] == 0) { text = 0; break; }      /* not text: pictures, archives */
            if (buf[i] == '\n') lines++;
        }
    fclose(f);
    if (text) counted += lines;
    return 0;
}

static void cache_path(char *out, const char *name, const char *version)
{
    const char *home = getenv("HOME");
    snprintf(out, PATH, "%s/.cache/mask/lines/%s%s%s", home ? home : "/tmp", name, version[0] ? "-" : "", version);
}

long long lines_known(const char *name, const char *version)
{
    char path[PATH];
    long long n = -1;
    FILE *f;
    cache_path(path, name, version);
    if ((f = fopen(path, "r"))) {
        if (fscanf(f, "%lld", &n) != 1) n = -1;
        fclose(f);
    }
    return n;
}

static void count_lines(const char *folder, const char *name, const char *version)
{
    char path[PATH], dir[PATH];
    FILE *f;
    counted = 0;
    nftw(folder, count_file, 32, FTW_PHYS);
    cache_path(path, name, version);
    snprintf(dir, sizeof dir, "%s", path);
    *strrchr(dir, '/') = '\0';
    run("mkdir", "-p", dir, NULL);
    if ((f = fopen(path, "w"))) { fprintf(f, "%lld\n", counted); fclose(f); }
    say("lines of code: %lld", counted);
}

int cmd_source(int argc, char **argv)
{
    char want[LINE], got[PATH], dest[PATH], *line;
    const char *home = getenv("HOME");
    struct place p;
    struct stat st;

    if (argc < 2)
        return fail("which file? (mask source FILE)");
    if (place_find(argv[1], &p))
        return 1;
    if (!p.name[0])
        return fail("%s isn't from a Guix program, so there's no recipe or source to fetch", argv[1]);

    /* 1. Ask Guix where this exact version's source is (it downloads it if needed). */
    snprintf(want, sizeof want, p.version[0] ? "%s@%s" : "%s", p.name, p.version);
    {
        char *ask[] = { "guix", "build", "--source", want, NULL };
        say("asking guix for the source of %s …", want);
        if (run_capture(ask, got, sizeof got))
            return fail("guix couldn't give the source of %s", want);
    }
    got[strcspn(got, "\n")] = '\0';   /* the first line is the path */
    line = got;
    if (stat(line, &st) != 0)
        return fail("guix said the source is at '%s', but nothing is there", line);

    /* 2. A folder is ready to read as it is. */
    if (S_ISDIR(st.st_mode)) {
        if (lines_known(p.name, p.version) < 0) count_lines(line, p.name, p.version);
        say("%s", line);
        return 0;
    }

    /* 3. A packed source (.tar.gz, .tar.xz …): unpack it once, into the cache. */
    snprintf(dest, sizeof dest, "%s/.cache/mask/source/%s%s%s", home ? home : "/tmp",
             p.name, p.version[0] ? "-" : "", p.version);
    if (!exists(dest) && (run("mkdir", "-p", dest, NULL) || run("tar", "-xf", line, "-C", dest, NULL)))
        return fail("could not unpack %s", line);
    if (lines_known(p.name, p.version) < 0)
        count_lines(dest, p.name, p.version);
    say("%s", dest);
    return 0;
}
