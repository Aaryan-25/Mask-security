/* source.c: fetch the source code of the program a file belongs to, ready to read.
   Our own pieces: from the address in the piece's note. Guix programs: asked from Guix.
   Asks Guix for that exact version's source; a packed source is unpacked once into
   ~/.cache/mask/source/NAME-VERSION. The last line printed is the folder (Needle opens it). */
// HOW THIS FILE FITS IN: "mask source FILE". place_find (place.c) says who owns the file; then either
// source_ours (our pieces: the note's address) or Guix ("guix build --source"). Downloads go to
// ~/.cache/mask/source/. It also counts lines of code; map.c reads those counts through lines_known().
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

/* ---- lines of code: counted once, kept in ~/.cache/mask/lines/NAME-VERSION ---- */
static long long counted;
// count_file(): called by nftw for every entry. Only plain files (FTW_F) are opened. Read 64 KB at a time,
// counting newline letters; a zero byte means it isn't text (a picture, an archive), so that file
// doesn't count at all. The total goes into "counted".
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

// cache_path(): where a program's line count is kept: ~/.cache/mask/lines/NAME-VERSION
// (or /tmp/... if HOME isn't set). One small file holding one number.
static void cache_path(char *out, const char *name, const char *version)
{
    const char *home = getenv("HOME");
    snprintf(out, PATH, "%s/.cache/mask/lines/%s%s%s", home ? home : "/tmp", name, version[0] ? "-" : "", version);
}

// lines_known(): read that number back; -1 means "never counted" (map.c then shows "-").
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

// count_lines(): count every file under FOLDER, make the cache folder, write the number, and print it.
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

/* Our own pieces: the note says where the source is. A git address is cloned; anything else is
   downloaded, its fingerprint checked (a mismatch is thrown away), and unpacked. */
// source_ours(): order:
// 1. read the piece's note; without a "source:" line there's nothing to fetch.
// 2. if the cache folder already exists, skip fetching (it's only fetched once).
// 3. a git source (fingerprint "git HASH", ".git" or github.com in the address): git clone, then check out
// exactly that commit if the note gives one.
// 4. anything else: download with curl; if the fingerprint is "sha256 ...", compare the download's
// sha256 with it and throw both away if they differ; then unpack with tar.
// If the fingerprint is missing or another kind, the download is NOT checked.
// 5. count its lines if not counted yet, and print the folder last (Needle opens that last line).
static int source_ours(const struct place *p, const char *home)
{
    char root[PATH] = "", dest[PATH], file[PATH], sum[LINE];
    struct note n;
    const char *folder = strrchr(p->item, '/') + 1;

    if (p->save[0])
        save_path(root, p->save);
    if (note_read(root, folder, &n) != 0 || !n.source[0])
        return fail("%s has no note saying where its source is", folder);
    snprintf(dest, sizeof dest, "%s/.cache/mask/source/%s", home ? home : "/tmp", folder);
    if (!exists(dest)) {
        say("getting the source of %s from %s …", folder, n.source);
        if (!strncmp(n.fingerprint, "git ", 4) || strstr(n.source, ".git") || strstr(n.source, "github.com/")) {
            if (run("git", "clone", "-q", n.source, dest, NULL)) {
                run("rm", "-rf", dest, NULL);
                return fail("couldn't get %s", n.source);
            }
            if (!strncmp(n.fingerprint, "git ", 4))
                run("git", "-C", dest, "checkout", "-q", n.fingerprint + 4, NULL);
        } else {
            snprintf(file, sizeof file, "%s.download", dest);
            if (run("mkdir", "-p", dest, NULL) || run("curl", "-fsSL", "-o", file, n.source, NULL)) {
                run("rm", "-rf", file, dest, NULL);    /* no empty folder left behind to be trusted next time */
                return fail("couldn't download %s", n.source);
            }
            if (!strncmp(n.fingerprint, "sha256 ", 7)) {
                char *ask[] = { "sha256sum", file, NULL };
                if (run_capture(ask, sum, sizeof sum) || strncmp(sum, n.fingerprint + 7, 64) != 0) {
                    run("rm", "-rf", file, dest, NULL);
                    return fail("the download doesn't match %s's fingerprint: thrown away", folder);
                }
            }
            if (run("tar", "-xf", file, "-C", dest, NULL)) {
                run("rm", "-rf", file, dest, NULL);
                return fail("could not unpack %s", file);
            }
            remove(file);
        }
    }
    if (lines_known(n.name, n.version) < 0)
        count_lines(dest, n.name, n.version);
    say("%s", dest);
    return 0;
}

// cmd_source(): our pieces go to source_ours(). A file with no Guix program name has no source to fetch.
// For Guix: ask for NAME@VERSION (that exact version); the first line guix prints is the source's path.
// A folder is used as it is; a packed file is unpacked once into the cache. Then count lines and print the folder.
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
    if (p.ours)
        return source_ours(&p, home);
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
    if (!exists(dest) && (run("mkdir", "-p", dest, NULL) || run("tar", "-xf", line, "-C", dest, NULL))) {
        run("rm", "-rf", dest, NULL);                  /* no half-unpacked folder left behind */
        return fail("could not unpack %s", line);
    }
    if (lines_known(p.name, p.version) < 0)
        count_lines(dest, p.name, p.version);
    say("%s", dest);
    return 0;
}
