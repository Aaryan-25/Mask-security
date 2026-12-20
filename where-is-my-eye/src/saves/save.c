/* save.c: make a save.
   A save is three things: a copy, a size limit, a permissions file. */
// HOW THIS FILE FITS IN: "mask save [NAME] [--from SAVE] [--size 20G]".
// Uses valid_name/save_find (settings.c), conf_* (conf.c) and run (run.c, to call btrfs).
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
    // Read the words one by one: "--from X" and "--size X" take the next word as their value (++i skips it);
    // the first plain word is the name; anything else (a second name, an unknown switch) is an error.
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--from") == 0 && i + 1 < argc)      from = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) size = argv[++i];
        else if (!name && argv[i][0] != '-')                     name = argv[i];
        else return fail("don't know '%s' (see: mask help)", argv[i]);
    }

    /* No name: a quick save, named by the time, like quick-2026-12-19-1900. */
    // If no name was given, make one from the clock (a quick save). Because the name starts with the
    // year, quick saves sort by time; mask load --quick depends on that.
    if (!name) {
        strftime(quick, sizeof quick, "quick-%Y-%m-%d-%H%M%S", localtime(&now));
        name = quick;
    }
    if (!valid_name(name))
        return fail("'%s' can't be a save's name: use letters, digits, '.', '_' and '-'", name);

    /* What to copy: another save, or the running system. */
    // If --from was given, copy that save (it must exist). If not, copy the "from" setting (normally "/":
    // the running system).
    if (from) {
        if (save_find(from, src, "mask save NAME --from SAVE"))
            return 1;
    } else {
        snprintf(src, sizeof src, "%s", S.from);
    }
    save_path(dst, name);
    // If a save with this name already exists, stop: a save is never overwritten.
    if (exists(dst))
        return fail("a save called '%s' already exists", name);

    /* Permissions: the same as the save it came from, or the safe defaults. */
    // Permissions: a copy of another save starts with that save's permissions; a new save starts with the
    // safe defaults. Then the made-date is set to now, and --size (if given) is checked by conf_set.
    // All of this happens BEFORE anything is copied, so a bad --size stops before the disk is touched.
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
    // If a size was asked for, set the limit. If that fails, the save still exists, so only warn
    // (usually space limits were never turned on: mask setup does that).
    if (strcmp(c.size, "none") != 0 && run("btrfs", "qgroup", "limit", c.size, dst, NULL))
        warn("the save is made, but its size limit isn't set: run  mask setup  once");

    /* 3. Permissions, written next to the save. */
    // Last step: write the permissions file. If this fails the save exists but has no file; the defaults then apply.
    if (conf_write(name, &c))
        return 1;

    say("saved '%s'", name);
    return 0;
}
