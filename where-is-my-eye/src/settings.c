/* settings.c: Mask's own settings, and where each save lives.
   Settings come from /etc/mask.conf (or the file named in $MASK_CONF).
   Every setting has a default, so the file can be missing. */
// HOW THIS FILE FITS IN: main.c calls settings_load() once at the start; after that every file reads
// the settings from S. This file also has small shared helpers about saves:
// where a save's folder and permissions file are, whether a save is running, and whether a name is allowed.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "mask.h"

struct settings S;

/* The defaults, used for anything the file doesn't set. */
// defaults(): fill every setting with its default first. Then the file only needs to list what's different.
// These defaults must match the ones written in mask.conf, or the notes there would be wrong.
static void defaults(void)
{
    snprintf(S.saves,   sizeof S.saves,   "/saves");
    snprintf(S.pieces,  sizeof S.pieces,  "/pieces");
    snprintf(S.rooms,   sizeof S.rooms,   "/etc/mask/rooms.conf");
    snprintf(S.data,    sizeof S.data,    "/data");
    snprintf(S.shared,  sizeof S.shared,  "/shared");
    snprintf(S.from,    sizeof S.from,    "/");
    snprintf(S.keep,    sizeof S.keep,    "mainframe");
    snprintf(S.direct,  sizeof S.direct,  "btrfs subvolume set-default {path}");
    /* Guix: a save's system, kernel and initrd sit behind its system link. */
    snprintf(S.system,  sizeof S.system,  "var/guix/profiles/system");
    snprintf(S.kernel,  sizeof S.kernel,  "var/guix/profiles/system/kernel/bzImage");
    snprintf(S.initrd,  sizeof S.initrd,  "var/guix/profiles/system/initrd");
    snprintf(S.memory,  sizeof S.memory,  "2048");
    snprintf(S.display, sizeof S.display, "gtk");
    S.append[0] = '\0';
}

/* Cut spaces off both ends of a string, in place. */
// trim(): first skip spaces at the front, then cut spaces off the end by moving the end mark back.
// It returns where the real text now starts.
static char *trim(char *s)
{
    char *end;
    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        *--end = '\0';
    return s;
}

/* Copy a value into a setting, if the key is one we know. */
// apply(): a table of "setting name -> where to store it". Look the key up; if found, copy the value in
// (snprintf cuts it if it's too long for its box). If the key isn't in the table, warn but carry on,
// so one typo doesn't stop Mask. To add a setting: add a box in mask.h, a default above, and a row here.
static void apply(const char *key, const char *value, int line)
{
    struct { const char *key; char *to; size_t size; } table[] = {
        { "saves",   S.saves,   sizeof S.saves   },
        { "pieces",  S.pieces,  sizeof S.pieces  },
        { "rooms",   S.rooms,   sizeof S.rooms   },
        { "data",    S.data,    sizeof S.data    },
        { "shared",  S.shared,  sizeof S.shared  },
        { "from",    S.from,    sizeof S.from    },
        { "keep",    S.keep,    sizeof S.keep    },
        { "direct",  S.direct,  sizeof S.direct  },
        { "system",  S.system,  sizeof S.system  },
        { "kernel",  S.kernel,  sizeof S.kernel  },
        { "initrd",  S.initrd,  sizeof S.initrd  },
        { "memory",  S.memory,  sizeof S.memory  },
        { "display", S.display, sizeof S.display },
        { "append",  S.append,  sizeof S.append  },
    };
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
        if (strcmp(key, table[i].key) == 0) {
            snprintf(table[i].to, table[i].size, "%s", value);
            return;
        }
    }
    warn("mask.conf line %d: unknown setting '%s'", line, key);
}

/* Read the settings file: lines of  key = value  with # for notes. */
int settings_load(void)
{
    // Which file: $MASK_CONF if set (the tests use this to point at a pretend file), otherwise /etc/mask.conf.
    const char *file = getenv("MASK_CONF") ? getenv("MASK_CONF") : "/etc/mask.conf";
    char line[LINE];
    int n = 0;
    FILE *f;

    defaults();
    f = fopen(file, "r");
    if (!f)
        return 0;   /* no file: the defaults are fine */

    // For each line: cut off anything after '#' (a note), then split at the first '='.
    // If there's no '=': a blank line is fine, anything else gets a warning and is skipped.
    // Otherwise the left side (trimmed) is the key and the right side (trimmed) is the value.
    // Because '#' is cut first, a value itself can never contain '#'.
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#'), *eq, *key, *value;
        n++;
        if (hash)
            *hash = '\0';
        eq = strchr(line, '=');
        if (!eq) {
            if (*trim(line))
                warn("mask.conf line %d: expected  key = value", n);
            continue;
        }
        *eq = '\0';
        key = trim(line);
        value = trim(eq + 1);
        apply(key, value, n);
    }
    fclose(f);
    return 0;
}

/* /saves/NAME: the save itself. */
void save_path(char *out, const char *name)
{
    snprintf(out, PATH, "%s/%s", S.saves, name);
}

/* /saves/NAME.conf: its permissions. Kept outside the save,
   so nothing running inside a save can change its own permissions. */
void conf_path(char *out, const char *name)
{
    snprintf(out, PATH, "%s/%s.conf", S.saves, name);
}

// exists(): 1 if something is at PATH (file, folder, anything stat can see), 0 if not.
int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* The running save is the one mounted as /. Same device and inode means same place. */
// is_running(): every file and folder has a device number and an "inode" number (its ID on that disk).
// If the save's folder has the same pair as "/", then the save IS the running system.
// Used so you can't delete or room-boot the save you're running from.
int is_running(const char *path)
{
    struct stat root, save;
    if (stat("/", &root) != 0 || stat(path, &save) != 0)
        return 0;
    return root.st_dev == save.st_dev && root.st_ino == save.st_ino;
}

/* A save's name: letters, digits, '.', '_' and '-'; not starting with '.' or '-'. */
// valid_name(): the rules for a save's name, checked in this order:
// not empty, not over 100 letters, not starting with '.' (hidden) or '-' (looks like a switch),
// not ending in ".conf" (would clash with permissions files), and only letters, digits, '.', '_' or '-'.
// These rules are also what stops "../etc" from reaching outside the saves folder.
int valid_name(const char *name)
{
    size_t len = strlen(name);
    if (len == 0 || len > 100 || name[0] == '.' || name[0] == '-')
        return 0;
    if (len > 5 && strcmp(name + len - 5, ".conf") == 0)
        return 0;
    for (const char *p = name; *p; p++)
        if (!isalnum((unsigned char)*p) && !strchr("._-", *p))
            return 0;
    return 1;
}

/* The save called NAME: checks the name and that it exists, and puts its path in PATH.
   Returns 0 when it's there; otherwise says what's wrong (USE is how the command is written). */
// save_find(): the check most commands do first. In order: was a name given? is it a valid name?
// does that save exist? Each "no" prints why and returns 1, so the command can just stop.
int save_find(const char *name, char *path, const char *use)
{
    if (!name || !name[0])
        return fail("which save? (%s)", use);
    if (!valid_name(name))
        return fail("'%s' isn't a save's name", name);
    save_path(path, name);
    if (!exists(path))
        return fail("there's no save called '%s' (mask list shows them)", name);
    return 0;
}
