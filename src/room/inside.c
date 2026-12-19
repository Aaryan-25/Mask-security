/* inside.c: follow a path inside a save, the way the save itself would see it.
   Guix reaches its kernel through links like  /var/guix/profiles/system -> /gnu/store/...-system .
   Those links point at the save's own /gnu/store, so they must be followed inside the save,
   never on the running system. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../mask.h"

/* Turn PATH (inside the save at ROOT) into the real path as the save sees it, in GUEST.
   GUEST is an absolute path inside the save, like /gnu/store/...-system/kernel/bzImage.
   Returns 0 when every part was found, 1 when something is missing. */
int inside(const char *root, const char *path, char *guest)
{
    char rest[PATH], word[PATH], next[PATH], host[PATH], target[PATH], joined[PATH];
    int links = 0;

    snprintf(rest, sizeof rest, "%s", path);
    guest[0] = '\0';                               /* "" stands for the save's top, "/" */

    while (rest[0]) {
        /* Take the first part off the front of rest. */
        char *start = rest, *slash;
        struct stat st;
        ssize_t n;

        while (*start == '/')
            start++;
        slash = strchr(start, '/');
        snprintf(word, sizeof word, "%.*s", slash ? (int)(slash - start) : (int)strlen(start), start);
        memmove(rest, slash ? slash : start + strlen(start), strlen(slash ? slash : "") + 1);

        if (word[0] == '\0' || strcmp(word, ".") == 0)
            continue;
        if (strcmp(word, "..") == 0) {             /* up one: cut the last part of guest */
            char *last = strrchr(guest, '/');
            if (last)
                *last = '\0';
            continue;
        }

        snprintf(next, sizeof next, "%s/%s", guest, word);
        snprintf(host, sizeof host, "%s%s", root, next);
        if (lstat(host, &st) != 0)
            return 1;                              /* not in the save */

        if (!S_ISLNK(st.st_mode)) {                /* a plain folder or file: step into it */
            snprintf(guest, PATH, "%s", next);
            continue;
        }

        /* A link: read where it points, and carry on from there with what's left. */
        if (++links > 40)
            return 1;
        n = readlink(host, target, sizeof target - 1);
        if (n < 0)
            return 1;
        target[n] = '\0';
        if (target[0] == '/')
            guest[0] = '\0';                       /* points from the top of the save */
        snprintf(joined, sizeof joined, "%s%s", target, rest);
        snprintf(rest, sizeof rest, "%s", joined);
    }
    if (guest[0] == '\0')
        snprintf(guest, PATH, "/");
    return 0;
}
