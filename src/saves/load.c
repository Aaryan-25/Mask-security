/* load.c: load a save, the way its permissions say.
     direct: it boots next time the computer starts (full speed, full control).
     room:   a sealed copy runs in QEMU now, and is deleted when closed. */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include "../mask.h"

/* Swap {path} and {name} in one word of the direct command. */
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
    if (argc < 2 || !valid_name(argv[1]))
        return fail("which save? (mask load NAME, or mask load --quick)");
    save_path(path, argv[1]);
    if (!exists(path))
        return fail("there's no save called '%s'", argv[1]);
    conf_read(argv[1], &c);

    if (strcmp(c.load, "room") == 0)
        return room_run(argv[1], &c, 0);

    if (is_running(path))
        return say("'%s' is already the running save", argv[1]), 0;
    if (boot_next(argv[1], path))
        return fail("could not set '%s' to boot", argv[1]);
    say("'%s' loads when you restart", argv[1]);
    return 0;
}
