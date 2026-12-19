/* save.c: make a save.
   A save is three things: a copy, a size limit, a permissions file. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../mask.h"

int cmd_save(int argc, char **argv)
{
    const char *name = NULL, *from = NULL, *size = NULL;
    char quick[64], src[PATH], dst[PATH];
    struct save_conf c;
    time_t now = time(NULL);

    /* Read the words: an optional name, --from SAVE, --size 20G. */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--from") == 0 && i + 1 < argc)      from = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) size = argv[++i];
        else if (!name && argv[i][0] != '-')                     name = argv[i];
        else return fail("don't know '%s' (see: mask help)", argv[i]);
    }

    /* No name: a quick save, named by the time, like quick-2026-12-19-1900. */
    if (!name) {
        strftime(quick, sizeof quick, "quick-%Y-%m-%d-%H%M%S", localtime(&now));
        name = quick;
    }
    if (!valid_name(name))
        return fail("'%s' can't be a save's name: use letters, digits, '.', '_' and '-'", name);

    /* What to copy: another save, or the running system. */
    if (from) {
        if (!valid_name(from))
            return fail("'%s' isn't a save's name", from);
        save_path(src, from);
        if (!exists(src))
            return fail("there's no save called '%s'", from);
    } else {
        snprintf(src, sizeof src, "%s", S.from);
    }
    save_path(dst, name);
    if (exists(dst))
        return fail("a save called '%s' already exists", name);

    /* Permissions: the same as the save it came from, or the safe defaults. */
    if (from)
        conf_read(from, &c);
    else
        conf_defaults(&c);
    strftime(c.made, sizeof c.made, "%Y-%m-%d %H:%M", localtime(&now));
    if (size && conf_set(&c, "size", size))
        return 1;

    /* 1. Copy: a btrfs snapshot. Instant; uses space only for what changes later. */
    if (run("btrfs", "subvolume", "snapshot", src, dst, NULL))
        return fail("could not copy %s", src);

    /* 2. Space: cap how big this save can grow. */
    if (strcmp(c.size, "none") != 0 && run("btrfs", "qgroup", "limit", c.size, dst, NULL))
        warn("the save is made, but its size limit isn't set: run  mask setup  once");

    /* 3. Permissions, written next to the save. */
    if (conf_write(name, &c))
        return 1;

    say("saved '%s'", name);
    return 0;
}
