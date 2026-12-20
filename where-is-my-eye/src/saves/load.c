/* load.c: load a save, the way its permissions say.
     direct: it boots next time the computer starts (full speed, full control).
     room:   a sealed copy runs in QEMU now (mantle-of-lies/src/room.c), and is deleted when closed. */
// HOW THIS FILE FITS IN: "mask load NAME" and "mask load --quick". It reads the save's "load" permission
// (conf.c) and either sets the save to boot next (direct) or hands it to room_run (mantle-of-lies/src/room.c).
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include "../mask.h"

/* Swap {path} and {name} in one word of the direct command. */
// fill(): walk through WORD letter by letter. Where it sees "{path}" or "{name}", write the real
// value instead and skip those 6 letters; any other letter is copied as it is.
// n counts how much is written; it's kept below SIZE so the box never overflows.
static void fill(char *out, size_t size, const char *word, const char *path, const char *name)
{
    size_t n = 0;
    while (*word && n + 1 < size) {
        const char *with = NULL;
        if (strncmp(word, "{path}", 6) == 0)      with = path, word += 6;
        else if (strncmp(word, "{name}", 6) == 0) with = name, word += 6;
        if (with)
            n += snprintf(out + n, size - n, "%s", with);
        else
            out[n++] = *word++;
        if (n >= size)
            n = size - 1;
    }
    out[n] = '\0';
}

/* Run the 'direct' setting: split into words, fill in the save, run without a shell. */
// boot_next(): the "direct" setting from mask.conf is one line like "btrfs subvolume set-default {path}".
// strtok cuts it at spaces into words (at most 16; any more are dropped), fill() swaps in the save,
// and the words are run directly (no shell). So quotes in the setting are not understood, only spaces.
static int boot_next(const char *name, const char *path)
{
    char copy[LINE], words[16][PATH], *argv[17];
    int n = 0;

    snprintf(copy, sizeof copy, "%s", S.direct);
    for (char *w = strtok(copy, " \t"); w && n < 16; w = strtok(NULL, " \t")) {
        fill(words[n], PATH, w, path, name);
        argv[n] = words[n];
        n++;
    }
    argv[n] = NULL;
    if (n == 0)
        return fail("the 'direct' setting in mask.conf is empty");
    return run_argv(argv);
}

/* The newest quick save's name (they're named by the time, so the last one in order). */
// newest_quick(): quick saves are named quick-YEAR-MONTH-DAY-TIME, so the alphabetically last one is the newest.
// It keeps whichever "quick-" name compares bigger than the best so far (strcmp > 0).
static int newest_quick(char *out)
{
    struct dirent *e;
    DIR *d = opendir(S.saves);
    out[0] = '\0';
    if (!d)
        return fail("no saves yet");
    while ((e = readdir(d)) != NULL)
        if (strncmp(e->d_name, "quick-", 6) == 0 && valid_name(e->d_name) && strcmp(e->d_name, out) > 0)
            snprintf(out, LINE, "%s", e->d_name);
    closedir(d);
    return out[0] ? 0 : fail("no quick saves yet (make one with  mask save)");
}

// Order: (1) --quick is swapped for the newest quick save's name, (2) the save is checked,
// (3) its permissions are read, (4) "room" goes to a sealed QEMU copy right now,
// (5) otherwise, if it's already running there's nothing to do, (6) else it's set to boot next restart.
int cmd_load(int argc, char **argv)
{
    char path[PATH], quick[LINE];
    struct save_conf c;

    /* mask load --quick: the newest quick save (like F9 in a game). */
    if (argc > 1 && strcmp(argv[1], "--quick") == 0) {
        if (newest_quick(quick))
            return 1;
        argv[1] = quick;
    }
    if (save_find(argc > 1 ? argv[1] : NULL, path, "mask load NAME, or mask load --quick"))
        return 1;
    conf_read(argv[1], &c);

    // load = room: the save is never booted for real; it runs as a throwaway copy (0 = don't keep changes).
    if (strcmp(c.load, "room") == 0)
        return room_run(argv[1], &c, 0);

    if (is_running(path))
        return say("'%s' is already the running save", argv[1]), 0;
    if (boot_next(argv[1], path))
        return fail("could not set '%s' to boot", argv[1]);
    say("'%s' loads when you restart", argv[1]);
    return 0;
}
