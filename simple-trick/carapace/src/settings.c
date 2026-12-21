/* settings.c: Carapace's settings, from /etc/carapace.conf (or the file in $CARAPACE_CONF).
   Lines of  key = value, # for notes. Every setting has a default, so the file can be missing. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "carapace.h"

/* S: the one shared settings box (declared in carapace.h, so every file can read it). */
struct settings S;

/* trim: cut spaces/tabs/newlines off both ends of a piece of text.
   Logic: skip spaces at the front (move the start forward), then while the last letter is a space,
   overwrite it with the "end of text" mark. It changes the text in place and returns the new start. */
static char *trim(char *s)
{
    char *end;
    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        *--end = 0;
    return s;
}

/* settings_load: fill S. Order matters:
     1. pick the file: $CARAPACE_CONF if set (tests use this), else /etc/carapace.conf
     2. put the DEFAULTS into S first,
     3. if the file can't be opened, stop there: the defaults stay (not an error, returns 0),
     4. otherwise read it line by line and let each known "key = value" replace its default. */
int settings_load(void)
{
    const char *file = getenv("CARAPACE_CONF") ? getenv("CARAPACE_CONF") : "/etc/carapace.conf";
    char line[LINE], *eq, *key;
    int n = 0;
    FILE *f;

    /* Step 2: the defaults. Change these and every computer without a carapace.conf changes too. */
    snprintf(S.reports, sizeof S.reports, "Aaryan-25/golem-reports");
    snprintf(S.github,  sizeof S.github,  "https://api.github.com");
    /* Step 3: no file = keep the defaults. */
    if (!(f = fopen(file, "r")))
        return 0;
    /* Step 4: one line at a time. n counts lines, only so a warning can say which line is wrong. */
    while (fgets(line, sizeof line, f)) {
        n++;
        /* Skip the line if (after trimming) it starts with # (a note), or has no "=" in it (blank or junk).
           Note: a # in the MIDDLE of a line is not treated as a note; it becomes part of the value. */
        if (*trim(line) == '#' || !(eq = strchr(line, '=')))
            continue;
        /* Cut the line in two at the "=": before it is the key, after it (eq + 1) is the value. */
        *eq = 0;
        key = trim(line);
        /* Known keys replace their default; anything else gets a warning but does not stop the program,
           so a typo in the file never locks you out. */
        if (!strcmp(key, "reports"))
            snprintf(S.reports, sizeof S.reports, "%s", trim(eq + 1));
        else if (!strcmp(key, "github"))
            snprintf(S.github, sizeof S.github, "%s", trim(eq + 1));
        else
            warn("carapace.conf line %d: unknown setting '%s'", n, key);
    }
    fclose(f);
    return 0;
}

/* exists: is there a file or folder at PATH? Used to check the work folder and leftover task files.
   (The #include is here, in the middle of the file, because only this function needs it. It still works.) */
/* Is there something at PATH? */
#include <sys/stat.h>
int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}
