/* pieces.c: our own map, without Guix. The Guix idea, kept simple:
     every piece lives in its own folder, /pieces/NAME-VERSION/ (links in /bin point into it),
     and that folder holds a note, /pieces/NAME-VERSION/piece, written when the piece was built:
         name: curl
         version: 8.17.0
         what: downloads
         source: https://curl.se/download/curl-8.17.0.tar.xz
         fingerprint: sha256 4b3d...
         built-with: musl-1.2.5 openssl-3.3.2      (baked inside it while building)
         needs: certificates-2025 busybox-1.37.0   (other pieces it uses while running)
   So any file's path says which piece owns it, and the notes say how the pieces are glued together.
     mask breaks NAME [SAVE]   which pieces need NAME: what breaks if you swap or remove it */
// HOW THIS FILE FITS IN: the helpers every "our own map" command uses: note_read (one note),
// pieces_each (every piece), piece_here (is a piece folder there?), and mask breaks.
// ROOT is "" for the running system, or a save's folder (/saves/NAME) to look inside that save.
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include "../mask.h"

/* Read the note of the piece in FOLDER (like curl-8.17.0) under ROOT ("" or a save). 0 = read. */
// note_read(): wipe the note, remember the folder name, open ROOT/pieces/FOLDER/piece.
// Then for every line, compare its start with each known key ("name: ", "version: " ...);
// when one matches, the rest of the line is stored in that field. Unknown lines are ignored,
// and if a key appears twice the last one wins. Returns 1 if there's no note file.
int note_read(const char *root, const char *folder, struct note *n)
{
    char path[PATH], line[LINE];
    FILE *f;

    memset(n, 0, sizeof *n);
    snprintf(n->folder, sizeof n->folder, "%s", folder);
    snprintf(path, sizeof path, "%s%s/%s/piece", root, S.pieces, folder);
    if (!(f = fopen(path, "r")))
        return 1;
    while (fgets(line, sizeof line, f)) {
        struct { const char *key; char *to; size_t size; } keys[] = {
            { "name: ", n->name, sizeof n->name }, { "version: ", n->version, sizeof n->version },
            { "what: ", n->what, sizeof n->what }, { "source: ", n->source, sizeof n->source },
            { "fingerprint: ", n->fingerprint, sizeof n->fingerprint },
            { "built-with: ", n->built_with, sizeof n->built_with }, { "needs: ", n->needs, sizeof n->needs },
        };
        line[strcspn(line, "\n")] = '\0';
        for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
            if (!strncmp(line, keys[i].key, strlen(keys[i].key)))
                snprintf(keys[i].to, keys[i].size, "%s", line + strlen(keys[i].key));
    }
    fclose(f);
    return 0;
}

/* Call EACH for every piece under ROOT. Returns how many pieces there are, or -1 if there's no /pieces. */
// pieces_each(): open the pieces folder; if it doesn't exist return -1 (callers read that as "no map here").
// For every entry not starting with '.': read its note (or, if there is none, use the folder name as the name)
// and call EACH with it. EACH is a function given by the caller, so the same walk serves map, breaks, rooms, strays.
int pieces_each(const char *root, void (*each)(const struct note *n, void *data), void *data)
{
    char dir[PATH];
    struct dirent *e;
    struct note n;
    int found = 0;
    DIR *d;

    snprintf(dir, sizeof dir, "%s%s", root, S.pieces);
    if (!(d = opendir(dir)))
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        if (note_read(root, e->d_name, &n) != 0)
            snprintf(n.name, sizeof n.name, "%s", e->d_name);   /* a folder with no note: still on the map */
        each(&n, data);
        found++;
    }
    closedir(d);
    return found;
}

/* Is the piece FOLDER (like busybox-1.37.0) there under ROOT? */
int piece_here(const char *root, const char *folder)
{
    char path[PATH];
    snprintf(path, sizeof path, "%s%s/%s", root, S.pieces, folder);
    return exists(path);
}

/* Does the list LIST (space-separated NAME-VERSION) mention the piece called NAME (any version)? */
// mentions(): does a space-separated list (like "busybox-1.37.0 certificates-2025") name the piece NAME?
// A word matches if it IS the name, or starts with NAME followed by '-' (any version).
static int mentions(const char *list, const char *name)
{
    char copy[LINE];
    size_t len = strlen(name);
    snprintf(copy, sizeof copy, "%s", list);
    for (char *w = strtok(copy, " "); w; w = strtok(NULL, " "))
        if (!strcmp(w, name) || (!strncmp(w, name, len) && w[len] == '-'))
            return 1;
    return 0;
}

struct ask { const char *name; int found; };
// needs_it(): called for every piece by pieces_each. If that piece's "needs" names our piece, print it
// (it would break while running); if its "built-with" names it, print it (it needs a rebuild).
// found counts how many were printed.
static void needs_it(const struct note *n, void *data)
{
    struct ask *a = data;
    if (mentions(n->needs, a->name))
        printf("  %-28s needs it while running\n", n->folder), a->found++;
    if (mentions(n->built_with, a->name))
        printf("  %-28s was built with it (rebuild it after a swap)\n", n->folder), a->found++;
}

// mask breaks NAME [SAVE]: with a SAVE, root becomes that save's folder so its pieces are checked instead.
// If no piece names NAME at all, it says "nothing else uses it".
int cmd_breaks(int argc, char **argv)
{
    char root[PATH] = "";
    struct ask a = { 0 };

    if (argc < 2)
        return fail("which piece? (mask breaks NAME [SAVE])");
    if (argc > 2 && save_find(argv[2], root, "mask breaks NAME [SAVE]"))
        return 1;
    a.name = argv[1];
    printf("If you swap or remove %s:\n", a.name);
    if (pieces_each(root, needs_it, &a) < 0)
        return fail("no %s here: this system has no pieces on the map", S.pieces);
    if (!a.found)
        printf("  nothing else uses it\n");
    return 0;
}
