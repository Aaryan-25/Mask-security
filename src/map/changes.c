/* changes.c: every file made, changed, moved or deleted since a save, anywhere in the system.
   btrfs can list the differences between two snapshots (send --no-data | receive --dump);
   this reads that list and says it plainly:
       made     /home/you/.config/prog/settings
       changed  /etc/note
       moved    /etc/renamed   (was /etc/old)
       deleted  /etc/hostname
   mask changes SAVE          since SAVE, up to now (the running system)
   mask changes SAVE OTHER    from SAVE to the save OTHER                                  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../mask.h"

struct change { char *path, *from; const char *what; };
static struct change *list;
static int count, room;

/* The entry for PATH (made if missing). */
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

static struct change *find(const char *path)
{
    for (int i = 0; i < count; i++)
        if (strcmp(list[i].path, path) == 0)
            return &list[i];
    return NULL;
}

/* Read one escaped path ("etc/with\ space") from S into OUT; returns where it stopped. */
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
static const char *strip(const char *p)
{
    if (strncmp(p, "./", 2) == 0) p += 2;
    const char *slash = strchr(p, '/');
    return slash ? slash : "/";
}

/* A temporary name btrfs gives a new file before renaming it: o257-12-0 */
static int temporary(const char *path)
{
    const char *base = strrchr(path, '/');
    unsigned a, b, c;
    char end;
    return base && sscanf(base + 1, "o%u-%u-%u%c", &a, &b, &c, &end) == 3;
}

/* Read one line of the dump and note what it means. */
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
static int read_dump(const char *old, const char *now)
{
    char *argv[] = { "sh", "-c", "btrfs send --no-data -q -p \"$1\" \"$2\" | btrfs receive --dump",
                     "sh", (char *)old, (char *)now, NULL };
    char line[PATH * 2];
    int fd[2], status;
    pid_t pid;
    FILE *in;

    if (pipe(fd) != 0 || (pid = fork()) < 0)
        return fail("could not start btrfs");
    if (pid == 0) {
        dup2(fd[1], STDOUT_FILENO);
        close(fd[0]);
        close(fd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fd[1]);
    in = fdopen(fd[0], "r");
    while (fgets(line, sizeof line, in))
        note(line);
    fclose(in);
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : fail("btrfs couldn't compare them");
}

int cmd_changes(int argc, char **argv)
{
    char save[PATH], other[PATH], a[PATH], b[PATH], tag[64];
    int result, shown = 0;

    if (argc < 2 || !valid_name(argv[1]))
        return fail("since which save? (mask changes SAVE [OTHER])");
    save_path(save, argv[1]);
    if (!exists(save))
        return fail("there's no save called '%s'", argv[1]);
    if (argc > 2) {
        if (!valid_name(argv[2]))
            return fail("'%s' isn't a save's name", argv[2]);
        save_path(other, argv[2]);
        if (!exists(other))
            return fail("there's no save called '%s'", argv[2]);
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
