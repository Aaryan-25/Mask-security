/* changes.c: every file made, changed, moved or deleted since a save, anywhere in the system.
   btrfs can list the differences between two snapshots (send --no-data | receive --dump);
   this reads that list and says it plainly:
       made     /home/you/.config/prog/settings
       changed  /etc/note
       moved    /etc/renamed   (was /etc/old)
       deleted  /etc/hostname
   mask changes SAVE          since SAVE, up to now (the running system)
   mask changes SAVE OTHER    from SAVE to the save OTHER                                  */
// HOW THIS FILE FITS IN: "mask changes". It makes two read-only copies (btrfs needs read-only ones),
// runs btrfs to list the differences (through run_lines in run.c), turns each dump line into made/changed/
// moved/deleted with note(), deletes the copies, and prints the list sorted by path.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../mask.h"

struct change { char *path, *from; const char *what; };
static struct change *list;
static int count, room;

/* The entry for PATH (made if missing). */
// entry(): find the row for PATH; if there isn't one, add it (growing the list by doubling, from 256).
// Every path gets only one row, so many writes to one file still show as one "changed".
static struct change *entry(const char *path)
{
    for (int i = 0; i < count; i++)
        if (strcmp(list[i].path, path) == 0)
            return &list[i];
    if (count == room) {
        room = room ? room * 2 : 256;
        list = realloc(list, room * sizeof *list);
    }
    list[count] = (struct change){ strdup(path), NULL, NULL };
    return &list[count++];
}

// find(): like entry(), but returns nothing instead of adding a row.
static struct change *find(const char *path)
{
    for (int i = 0; i < count; i++)
        if (strcmp(list[i].path, path) == 0)
            return &list[i];
    return NULL;
}

/* Read one escaped path ("etc/with\ space") from S into OUT; returns where it stopped. */
// read_path(): btrfs writes a space in a name as "\ " (backslash space). Copy letters until an
// unescaped space or the end; a backslash means "take the next letter as it is".
static const char *read_path(const char *s, char *out)
{
    int n = 0;
    while (*s == ' ')
        s++;
    while (*s && *s != ' ' && *s != '\n' && n < PATH - 1) {
        if (*s == '\\' && s[1])
            s++;
        out[n++] = *s++;
    }
    out[n] = '\0';
    return s;
}

/* "./.b/etc/note" -> "/etc/note" (cut the snapshot's own name). */
// strip(): btrfs names every path starting with the copy's own name; cut that off so "/etc/note" is left.
static const char *strip(const char *p)
{
    if (strncmp(p, "./", 2) == 0) p += 2;
    const char *slash = strchr(p, '/');
    return slash ? slash : "/";
}

/* A temporary name btrfs gives a new file before renaming it: o257-12-0 */
// temporary(): btrfs first makes a new file under a made-up name like o257-12-0, then renames it.
// It matches exactly "o" + number-number-number with nothing after (the %c must NOT find a letter).
static int temporary(const char *path)
{
    const char *base = strrchr(path, '/');
    unsigned a, b, c;
    char end;
    return base && sscanf(base + 1, "o%u-%u-%u%c", &a, &b, &c, &end) == 3;
}

/* Read one line of the dump and note what it means. */
// note(): one dump line is "OPERATION path [dest=other]". Read the operation word and the path,
// and if there's "dest=", the second path (a rename's new name, or a link's other name). Then:
// - mkfile/mkdir/symlink/... : made.
// - rename: if it's a made-up temporary name being given its real name, the real name is "made"
// and the temporary row is blanked. Otherwise it's a real move: the new name is "moved (was old)".
// - link: a second name for an old file; shown as a move from the old name.
// - unlink/rmdir: if this name was the "from" of a move, it's already shown, so blank it.
// If the same run made it, made+deleted cancel out (blank). Otherwise "deleted".
// - write/update_extent/truncate/clone: "changed", unless it already has a stronger word (like made).
static void note(const char *line)
{
    char op[32], raw[PATH], dest[PATH] = "", path[PATH];
    const char *rest, *d;
    struct change *c;

    if (sscanf(line, "%31s", op) != 1)
        return;
    rest = read_path(line + strlen(op), raw);
    snprintf(path, sizeof path, "%s", strip(raw));
    if ((d = strstr(rest, "dest=")) != NULL) {
        read_path(d + 5, dest);
        char t[PATH];
        if (strncmp(dest, "./", 2) == 0) snprintf(t, sizeof t, "%s", strip(dest));   /* rename: ./.b/etc/x */
        else snprintf(t, sizeof t, "/%s", dest);                                     /* link: etc/x        */
        snprintf(dest, sizeof dest, "%s", t);
    }

    if (!strcmp(op, "mkfile") || !strcmp(op, "mkdir") || !strcmp(op, "symlink") ||
        !strcmp(op, "mknod") || !strcmp(op, "mkfifo") || !strcmp(op, "mksock")) {
        entry(path)->what = "made";
    } else if (!strcmp(op, "rename")) {                 /* new file getting its name, or a real move */
        c = find(path);
        if (c && temporary(path)) {
            c->what = NULL;
            entry(dest)->what = "made";
        } else {
            struct change *to = entry(dest);
            to->what = "moved";
            to->from = strdup(path);
        }
    } else if (!strcmp(op, "link")) {                   /* a second name for an old file: a move, if the old name goes */
        struct change *to = entry(path);
        to->what = "moved";
        to->from = strdup(dest);
    } else if (!strcmp(op, "unlink") || !strcmp(op, "rmdir")) {
        int moved_away = 0;
        for (int i = 0; i < count; i++)
            if (list[i].from && strcmp(list[i].from, path) == 0)
                moved_away = 1;
        c = entry(path);
        if (moved_away) c->what = NULL;                 /* already shown as a move */
        else c->what = (c->what && strcmp(c->what, "made") == 0) ? NULL : "deleted";
    } else if (!strcmp(op, "write") || !strcmp(op, "update_extent") || !strcmp(op, "truncate") ||
               !strcmp(op, "clone")) {
        c = entry(path);
        if (!c->what)
            c->what = "changed";
    }
}

static int by_path(const void *a, const void *b)
{
    return strcmp(((const struct change *)a)->path, ((const struct change *)b)->path);
}

/* Run btrfs send | receive --dump, and note every line. */
static void each(const char *line, void *data) { (void)data; note(line); }
// read_dump(): this is the one place a shell (sh -c) is used, because two btrfs commands are joined by
// a pipe ("|"). The save paths are passed as $1 and $2, never pasted into the text, so they stay safe.
static int read_dump(const char *old, const char *now)
{
    char *argv[] = { "sh", "-c", "btrfs send --no-data -q -p \"$1\" \"$2\" | btrfs receive --dump",
                     "sh", (char *)old, (char *)now, NULL };
    return run_lines(argv, each, NULL) ? fail("btrfs couldn't compare them") : 0;
}

// cmd_changes(): order:
// 1. check SAVE; the other side is OTHER (a save) or the running system ('from' setting).
// 2. make two hidden read-only copies named with mask's process number (so two runs don't clash).
// If the second copy fails, delete the first before stopping.
// 3. read the differences (skipped with -n), then ALWAYS delete both copies.
// 4. sort by path and print. Blank rows and temporary names are skipped; a "made" folder is skipped when
// the next row is inside it (the file inside says enough).
int cmd_changes(int argc, char **argv)
{
    char save[PATH], other[PATH], a[PATH], b[PATH], tag[64];
    int result, shown = 0;

    if (save_find(argc > 1 ? argv[1] : NULL, save, "mask changes SAVE [OTHER]"))
        return 1;
    if (argc > 2) {
        if (save_find(argv[2], other, "mask changes SAVE [OTHER]"))
            return 1;
    } else {
        snprintf(other, sizeof other, "%s", S.from);
    }

    /* btrfs compares read-only snapshots: make two for a moment (hidden: their names start with a dot). */
    snprintf(tag, sizeof tag, "%ld", (long)getpid());
    snprintf(a, sizeof a, "%s/.changes-%s-from", S.saves, tag);
    snprintf(b, sizeof b, "%s/.changes-%s-to", S.saves, tag);
    if (run("btrfs", "-q", "subvolume", "snapshot", "-r", save, a, NULL))
        return fail("could not take a still copy of '%s'", argv[1]);
    if (run("btrfs", "-q", "subvolume", "snapshot", "-r", other, b, NULL)) {
        run("btrfs", "-q", "subvolume", "delete", a, NULL);
        return fail("could not take a still copy of %s", other);
    }

    result = dry_run ? 0 : read_dump(a, b);
    run("btrfs", "-q", "subvolume", "delete", a, b, NULL);
    if (result || dry_run)
        return result;

    /* Say it, in order. Folders made only to hold a new file are left out when the file is shown. */
    qsort(list, count, sizeof *list, by_path);
    for (int i = 0; i < count; i++) {
        struct change *c = &list[i];
        if (!c->what || temporary(c->path))
            continue;
        if (!strcmp(c->what, "made") && i + 1 < count &&
            !strncmp(list[i + 1].path, c->path, strlen(c->path)) && list[i + 1].path[strlen(c->path)] == '/')
            continue;
        if (c->from) printf("%-8s %s   (was %s)\n", c->what, c->path, c->from);
        else         printf("%-8s %s\n", c->what, c->path);
        shown++;
    }
    if (!shown)
        say("nothing changed since '%s'", argv[1]);
    return 0;
}
