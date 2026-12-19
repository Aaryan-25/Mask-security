/* source.c: fetch the source code of the Guix program a file belongs to, ready to read.
   Asks Guix for that exact version's source; a packed source is unpacked once into
   ~/.cache/mask/source/NAME-VERSION. The last line printed is the folder (Needle opens it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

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
        say("%s", line);
        return 0;
    }

    /* 3. A packed source (.tar.gz, .tar.xz …): unpack it once, into the cache. */
    snprintf(dest, sizeof dest, "%s/.cache/mask/source/%s%s%s", home ? home : "/tmp",
             p.name, p.version[0] ? "-" : "", p.version);
    if (!exists(dest) && (run("mkdir", "-p", dest, NULL) || run("tar", "-xf", line, "-C", dest, NULL)))
        return fail("could not unpack %s", line);
    say("%s", dest);
    return 0;
}
