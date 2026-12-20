/* strays.c: mask strays [SAVE]: every file that's off the map. A file is on the map when it's
     inside a piece (/pieces/NAME-VERSION/...), or a link into one (/bin/curl -> /pieces/...),
     in a piece's own data folder (/data/NAME/, NAME a piece that's here),
     in one of the shared folders (/shared/documents/ ...: the list is in rooms.conf),
     or in a place made while running (/dev /proc /run /tmp ...: rooms.conf), or in the saves folder.
   Anything else is a stray: no piece owns it. Exit 1 if there's any. */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../mask.h"

static char names[512][LINE];                 /* the pieces here, by name */
static int known, strays;
static const char *top;                       /* the system's root on this disk: "" or a save */

static void add_name(const struct note *n, void *data) { (void)data; if (known < 512) snprintf(names[known++], LINE, "%s", n->name); }

/* Is REL (like /data/curl) the same as, or inside, PLACE? */
static int under(const char *rel, const char *place)
{
    size_t len = strlen(place);
    return len && !strncmp(rel, place, len) && (rel[len] == '/' || rel[len] == '\0');
}

/* Is REL in one of the words of LIST (each word a place, or a name inside BASE)? */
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
