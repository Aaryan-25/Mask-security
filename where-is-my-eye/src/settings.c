/* settings.c: Mask's own settings, and where each save lives.
   Settings come from /etc/mask.conf (or the file named in $MASK_CONF).
   Every setting has a default, so the file can be missing. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "mask.h"

struct settings S;

/* The defaults, used for anything the file doesn't set. */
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
    const char *file = getenv("MASK_CONF") ? getenv("MASK_CONF") : "/etc/mask.conf";
    char line[LINE];
    int n = 0;
    FILE *f;

    defaults();
    f = fopen(file, "r");
    if (!f)
        return 0;   /* no file: the defaults are fine */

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

int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* The running save is the one mounted as /. Same device and inode means same place. */
int is_running(const char *path)
{
    struct stat root, save;
    if (stat("/", &root) != 0 || stat(path, &save) != 0)
        return 0;
    return root.st_dev == save.st_dev && root.st_ino == save.st_ino;
}

/* A save's name: letters, digits, '.', '_' and '-'; not starting with '.' or '-'. */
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
