/* conf.c: a save's permissions, in /saves/NAME.conf.
   A plain file of  key = value  lines that you can read and edit yourself. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "mask.h"

/* A new save starts closed: booted directly, no network or USB in rooms, nothing shared. */
void conf_defaults(struct save_conf *c)
{
    memset(c, 0, sizeof *c);
    snprintf(c->load,    sizeof c->load,    "direct");
    snprintf(c->network, sizeof c->network, "off");
    snprintf(c->usb,     sizeof c->usb,     "off");
    snprintf(c->folders, sizeof c->folders, "none");
    snprintf(c->size,    sizeof c->size,    "none");
}

/* Is this one of the words a key accepts? */
static int one_of(const char *value, const char *a, const char *b)
{
    return strcmp(value, a) == 0 || strcmp(value, b) == 0;
}

/* A size: a number with K, M, G or T after it, or "none". */
static int valid_size(const char *v)
{
    if (strcmp(v, "none") == 0)
        return 1;
    if (!isdigit((unsigned char)*v))
        return 0;
    while (isdigit((unsigned char)*v))
        v++;
    return v[0] && strchr("KMGT", v[0]) && v[1] == '\0';
}

/* Set one key, checking the value. Returns 0 when it was accepted. */
int conf_set(struct save_conf *c, const char *key, const char *value)
{
    if (strcmp(key, "load") == 0 && one_of(value, "direct", "room"))
        snprintf(c->load, sizeof c->load, "%s", value);
    else if (strcmp(key, "network") == 0 && one_of(value, "on", "off"))
        snprintf(c->network, sizeof c->network, "%s", value);
    else if (strcmp(key, "usb") == 0 && one_of(value, "on", "off"))
        snprintf(c->usb, sizeof c->usb, "%s", value);
    else if (strcmp(key, "folders") == 0 && !strchr(value, ' '))
        snprintf(c->folders, sizeof c->folders, "%s", value);
    else if (strcmp(key, "size") == 0 && valid_size(value))
        snprintf(c->size, sizeof c->size, "%s", value);
    else if (strcmp(key, "made") == 0)
        snprintf(c->made, sizeof c->made, "%s", value);
    else
        return fail("'%s = %s' isn't allowed (see: mask help)", key, value);
    return 0;
}

/* Read /saves/NAME.conf. A missing file gives the defaults. */
int conf_read(const char *name, struct save_conf *c)
{
    char path[PATH], line[LINE];
    FILE *f;

    conf_defaults(c);
    conf_path(path, name);
    f = fopen(path, "r");
    if (!f)
        return 1;

    while (fgets(line, sizeof line, f)) {
        char key[64], value[LINE];
        char *hash = strchr(line, '#');
        if (hash)
            *hash = '\0';
        if (sscanf(line, " made = %63[^\n]", c->made) == 1)
            continue;   /* the date has a space in it, so it's read whole */
        if (sscanf(line, " %63[a-z] = %1023s", key, value) == 2)
            conf_set(c, key, value);
    }
    fclose(f);
    return 0;
}

/* Write /saves/NAME.conf, with a note beside each line. */
int conf_write(const char *name, const struct save_conf *c)
{
    char path[PATH];
    FILE *f;

    conf_path(path, name);
    if (dry_run) {
        say("would write %s", path);
        return 0;
    }
    f = fopen(path, "w");
    if (!f)
        return fail("could not write %s", path);

    fprintf(f, "# Permissions for the save '%s'.\n", name);
    fprintf(f, "# Kept outside the save, so nothing inside it can change them.\n\n");
    fprintf(f, "made    = %s\n", c->made);
    fprintf(f, "load    = %-10s # direct (boots it), or room (a sealed QEMU copy)\n", c->load);
    fprintf(f, "network = %-10s # on or off, in a room\n", c->network);
    fprintf(f, "usb     = %-10s # on or off, in a room\n", c->usb);
    fprintf(f, "folders = %-10s # folders shared into a room, split by ':', or none\n", c->folders);
    fprintf(f, "size    = %-10s # space limit like 20G, or none\n", c->size);
    fclose(f);
    return 0;
}
