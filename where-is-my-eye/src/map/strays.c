/* strays.c: mask strays [SAVE]: every file that's off the map. A file is on the map when it's
     inside a piece (/pieces/NAME-VERSION/...), or a link into one (/bin/curl -> /pieces/...),
     in a piece's own data folder (/data/NAME/, NAME a piece that's here),
     in one of the shared folders (/shared/documents/ ...: the list is in rooms.conf),
     or in a place made while running (/dev /proc /run /tmp ...: rooms.conf), or in the saves folder.
   Anything else is a stray: no piece owns it. Exit 1 if there's any. */
// HOW THIS FILE FITS IN: "mask strays [SAVE]". It loads rooms.conf (rooms.c) for the shared and
// "running" places, collects every piece's name (pieces_each in pieces.c), then walks the whole system.
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../mask.h"

static char names[512][LINE];                 /* the pieces here, by name */
static int known, strays;
static const char *top;                       /* the system's root on this disk: "" or a save */

// add_name(): remember each piece's name (at most 512), so /data/NAME folders can be matched to pieces.
static void add_name(const struct note *n, void *data) { (void)data; if (known < 512) snprintf(names[known++], LINE, "%s", n->name); }

/* Is REL (like /data/curl) the same as, or inside, PLACE? */
// under(): REL is PLACE itself, or inside it. The letter after PLACE must be '/' or the end, so that
// "/database" does NOT count as inside "/data". An empty PLACE never matches.
static int under(const char *rel, const char *place)
{
    size_t len = strlen(place);
    return len && !strncmp(rel, place, len) && (rel[len] == '/' || rel[len] == '\0');
}

/* Is REL in one of the words of LIST (each word a place, or a name inside BASE)? */
// in_list(): for each word in LIST, build BASE/word (or just the word when BASE is empty) and test under().
static int in_list(const char *rel, const char *base, const char *list)
{
    char copy[LINE], place[PATH];
    snprintf(copy, sizeof copy, "%s", list);
    for (char *w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
        snprintf(place, sizeof place, "%s%s%s", base, base[0] ? "/" : "", w);
        if (under(rel, place)) return 1;
    }
    return 0;
}

/* A whole folder that's on the map, so nothing inside it needs looking at. */
// owned_folder(): is this place on the map as a whole? Yes if it's in /pieces, in the saves folder,
// in a "running" place (/dev /proc ...), in one of the shared folders, or in /data/NAME for a piece that's here.
// Such places are skipped entirely, which also keeps the walk fast.
static int owned_folder(const char *rel)
{
    char place[PATH];
    if (under(rel, S.pieces) || under(rel, S.saves) || in_list(rel, "", rooms_running()) ||
        in_list(rel, S.shared, rooms_shared()))
        return 1;
    for (int i = 0; i < known; i++) {
        snprintf(place, sizeof place, "%s/%s", S.data, names[i]);
        if (under(rel, place)) return 1;
    }
    return 0;
}

// walk(): look at everything in one folder (ROOT + REL). For each entry:
// skip it if it's an owned place; go into it if it's a folder (walk calls itself: "recursion");
// a link that points into /pieces is fine; anything else is printed as a stray and counted.
// Links are looked at with lstat, so walk never follows a link out of the system.
// Only links written as full paths (/pieces/...) are recognised; a relative link into a piece counts as a stray.
static void walk(const char *rel)
{
    char host[PATH], child[PATH], link[PATH];
    struct dirent *e;
    struct stat st;
    DIR *d;

    snprintf(host, sizeof host, "%s%s", top, rel[0] ? rel : "/");
    if (!(d = opendir(host)))
        return;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        snprintf(child, sizeof child, "%s/%s", rel, e->d_name);
        snprintf(host, sizeof host, "%s%s", top, child);
        if (owned_folder(child) || lstat(host, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            walk(child);
            continue;
        }
        if (S_ISLNK(st.st_mode)) {
            ssize_t len = readlink(host, link, sizeof link - 1);
            if (len > 0 && (link[len] = '\0', under(link, S.pieces)))
                continue;                     /* a link into a piece */
        }
        printf("%s\n", child);
        strays++;
    }
    closedir(d);
}

// cmd_strays(): pick the root (a save, or the running system), reset the counters, load the rules and
// the piece names, walk from the top, and end with 1 if any stray was found (so scripts can tell).
int cmd_strays(int argc, char **argv)
{
    static char root[PATH];
    if (argc > 1 && save_find(argv[1], root, "mask strays [SAVE]"))
        return 1;
    if (argc < 2)
        snprintf(root, sizeof root, "%s", strcmp(S.from, "/") ? S.from : "");
    top = root, known = strays = 0;
    rooms_load(root);
    if (pieces_each(root, add_name, NULL) < 0)
        return fail("no %s here: this system has no pieces on the map", S.pieces);
    walk("");
    if (strays)
        printf("\n%d file(s) off the map: no piece owns them.\n", strays);
    else
        printf("No strays: every file belongs to a piece.\n");
    return strays ? 1 : 0;
}
