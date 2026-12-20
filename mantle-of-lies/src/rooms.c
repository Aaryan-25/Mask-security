/* rooms.c: reads rooms.conf (Mantle of Lies): the types and their defaults, each piece's exceptions,
   the one shared folder, the places made while running, and where refusals are logged.
     [type program]   room = yes   network = no   usb = no   shared = no
     [piece curl]     type = program   network = yes
   room_of("curl") gives curl's room: its type's defaults with curl's own changes on top. */
// HOW THIS FILE FITS IN: Mantle of Lies' rule reader. rooms_load() reads rooms.conf once into the list e[];
// room_of() answers "what may this piece do?". Used by mask run (run.c), mask rooms/refused (show.c),
// mask map (map.c, to group by type) and mask strays (strays.c, for the shared and running places).
// It's built into the same mask program (see where-is-my-eye/Makefile), so it includes mask.h from there.
#include <stdio.h>
#include <string.h>
#include "../../where-is-my-eye/src/mask.h"

#define MAX 256
// Each [type X] or [piece X] line becomes one entry: kind ("type"/"piece"), its name, its switches,
// and (for pieces) which type it belongs to. At most 256 entries; more are ignored.
// The three lists below start with built-in defaults, used when rooms.conf doesn't set them.
static struct entry { char kind[8], name[LINE]; struct room r; char type[LINE]; } e[MAX];
static int n;
static char shared_list[LINE] = "documents downloads pictures", running_list[LINE] = "/dev /proc /sys /run /tmp";
static char refused_log[PATH] = "/data/mask/refused.log";

/* Which switches a [type] or [piece] line set, so a piece only changes what it names. */
enum { ROOM = 1, NETWORK = 2, USB = 4, SHARED = 8, READONLY = 16 };

/* key = value: a switch (yes/no) or the type. */
// set(): "yes" or "on" means on; any other word means off. Besides storing the switch, it marks it in
// "set" (with |=, "add this flag") so later we know this line really named it.
static void set(struct entry *x, const char *key, const char *value)
{
    int on = !strcmp(value, "yes") || !strcmp(value, "on");
    if (!strcmp(key, "type"))          snprintf(x->type, sizeof x->type, "%s", value);
    else if (!strcmp(key, "room"))     x->r.room = on,     x->r.set |= ROOM;
    else if (!strcmp(key, "network"))  x->r.network = on,  x->r.set |= NETWORK;
    else if (!strcmp(key, "usb"))      x->r.usb = on,      x->r.set |= USB;
    else if (!strcmp(key, "shared"))   x->r.shared = on,   x->r.set |= SHARED;
    else if (!strcmp(key, "readonly")) x->r.readonly = on, x->r.set |= READONLY;
    else warn("rooms.conf: unknown switch '%s' in [%s %s]", key, x->kind, x->name);
}

/* Lay the switches FROM set on top of R. */
// apply(): copy only the switches FROM actually named. This is what lets a piece line say just
// "network = yes" and keep everything else from its type.
static void apply(struct room *r, const struct room *from)
{
    if (from->set & ROOM)     r->room = from->room;
    if (from->set & NETWORK)  r->network = from->network;
    if (from->set & USB)      r->usb = from->usb;
    if (from->set & SHARED)   r->shared = from->shared;
    if (from->set & READONLY) r->readonly = from->readonly;
}

/* Read ROOT + S.rooms. Returns 0 even when there's no file: then everything is "unknown". */
// rooms_load(): order:
// 1. find the file: for a save, follow S.rooms inside the save (it's often a link into a piece);
// for the running system, just ROOT + S.rooms.
// 2. no file: return with zero entries, so every piece is "unknown" (locked down).
// 3. for every line: cut notes after '#'. A "[...]" starts a new section. [type X] / [piece X] make a new entry
// and the rest of the same line can hold its switches. [shared], [running], [log] have no entry: their
// "key = value" line sets that list (the key's own word doesn't matter).
// 4. for entry lines: split into words and look for the pattern  word = word  to call set().
int rooms_load(const char *root)
{
    char path[PATH], line[LINE], section[LINE] = "", *w[64];
    struct entry *cur = NULL;
    FILE *f;

    n = 0;
    if (root[0] && inside(root, S.rooms, path) == 0) {       /* a save: follow its links inside it */
        char guest[PATH];
        snprintf(guest, sizeof guest, "%s", path);
        snprintf(path, sizeof path, "%s%s", root, guest);
    } else {
        snprintf(path, sizeof path, "%s%s", root, S.rooms);
    }
    if (!(f = fopen(path, "r")))
        return 0;
    while (fgets(line, sizeof line, f)) {
        char *rest = line, *hash = strchr(line, '#');
        int k = 0;
        if (hash) *hash = '\0';
        if (*rest == '[' && strchr(rest, ']')) {             /* [kind name] */
            char *close = strchr(rest, ']');
            *close = '\0';
            snprintf(section, sizeof section, "%s", rest + 1);
            rest = close + 1;
            cur = NULL;
            if ((!strncmp(section, "type ", 5) || !strncmp(section, "piece ", 6)) && n < MAX) {
                cur = &e[n++];
                memset(cur, 0, sizeof *cur);
                sscanf(section, "%7s %1023s", cur->kind, cur->name);
            }
        }
        if (!cur) {                                           /* [shared] [running] [log]: key = the rest */
            char *eq = strchr(rest, '=');
            if (!eq) continue;
            eq++;
            while (*eq == ' ') eq++;
            eq[strcspn(eq, "\n")] = '\0';
            if (!strcmp(section, "shared")) snprintf(shared_list, sizeof shared_list, "%s", eq);
            else if (!strcmp(section, "running")) snprintf(running_list, sizeof running_list, "%s", eq);
            else if (!strcmp(section, "log")) snprintf(refused_log, sizeof refused_log, "%s", eq);
            continue;
        }
        for (char *t = strtok(rest, " \t\n"); t && k < 64; t = strtok(NULL, " \t\n"))
            w[k++] = t;
        for (int i = 0; i + 2 < k; i++)                        /* key = value */
            if (!strcmp(w[i + 1], "="))
                set(cur, w[i], w[i + 2]), i += 2;
    }
    fclose(f);
    return 0;
}

// find(): search from the END of the list, so if a piece is listed twice the last line wins
// (the tests use this to add an exception at the end of the file).
static struct entry *find(const char *kind, const char *name)
{
    for (int i = n - 1; i >= 0; i--)                  /* the last line about it wins */
        if (!strcmp(e[i].kind, kind) && !strcmp(e[i].name, name))
            return &e[i];
    return NULL;
}

/* PIECE's room: its type's switches, then the piece's own. Not listed: "unknown", locked down. */
// room_of(): order of layers, each on top of the last:
// 1. the safe start: in a room, everything off;
// 2. the piece's type's switches (if the piece isn't listed, or its type has no [type] line: "unknown");
// 3. the piece's own switches.
// So forgetting a piece in rooms.conf can only make it MORE locked down, never less.
void room_of(const char *piece, struct room *r)
{
    struct entry *p = find("piece", piece), *t;
    const char *type = p && p->type[0] ? p->type : "unknown";

    memset(r, 0, sizeof *r);
    r->room = 1;                                  /* the safe start: a room, everything off */
    snprintf(r->type, sizeof r->type, "%s", find("type", type) ? type : "unknown");
    if ((t = find("type", r->type)))
        apply(r, &t->r);
    if (p)
        apply(r, &p->r);
}

/* The types in the order rooms.conf gives them, then "unknown" if it wasn't there. */
// rooms_types(): list the types in file order (for mask map's sections); "unknown" is added at the end
// if the file didn't have it, so unlisted pieces always have a section.
int rooms_types(char names[][32], int max)
{
    int k = 0, unknown = 0;
    for (int i = 0; i < n && k < max; i++)
        if (!strcmp(e[i].kind, "type")) {
            snprintf(names[k++], 32, "%s", e[i].name);
            unknown |= !strcmp(e[i].name, "unknown");
        }
    if (!unknown && k < max)
        snprintf(names[k++], 32, "unknown");
    return k;
}

const char *rooms_shared(void)  { return shared_list; }
const char *rooms_running(void) { return running_list; }
const char *rooms_log(void)     { return refused_log; }
