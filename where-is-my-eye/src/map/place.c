/* place.c: where a file really is, and which Guix program it belongs to.
   On Guix, almost everything is a link into /gnu/store/HASH-NAME-VERSION/...
   That store item names the program and its version, and Guix has a recipe and a source for it.
   A file inside a save is followed inside that save (its links point into the save's own store). */
// HOW THIS FILE FITS IN: place_find() is the first step of mask where, mask source and mask run.
// It takes a path and fills a "struct place" (mask.h): the real path, the save (if any), and the owner:
// a Guix store item (store_item) or one of our own pieces in /pieces (piece_item).
// For paths inside a save it uses inside() (inside.c) so links are followed within that save.
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "../mask.h"

/* A store item's own name, like 0123...xyz-grep-3.11: the program (grep) and version (3.11).
   Returns 1 when it has a name. */
// store_name(): split a store folder's name. Order: take the last part of the path; it must be longer than
// 33 letters with '-' at letter 33 (32-letter hash + dash), else it's not a store name (returns 0).
// Then skip the hash and look for the first '-' that is followed by a digit: before it is the name,
// after it the version. If there's no such dash, the whole thing is the name and the version stays empty.
// Guess rule weakness: a name that itself contains "-<digit>" would be split too early.
int store_name(const char *item, char *name, char *version)
{
    const char *base = strrchr(item, '/') ? strrchr(item, '/') + 1 : item, *dash;
    size_t len = strlen(base);

    name[0] = version[0] = '\0';
    /* The first 32 letters are the hash, then '-'. */
    if (len <= 33 || base[32] != '-')
        return 0;
    base += 33, len -= 33;

    /* The version starts at the first '-' followed by a digit: grep-3.11, gcc-toolchain-14.2.0 */
    for (dash = base; (dash = memchr(dash, '-', len - (dash - base))) != NULL; dash++)
        if (isdigit((unsigned char)dash[1]))
            break;
    if (dash) {
        snprintf(name, LINE, "%.*s", (int)(dash - base), base);
        snprintf(version, LINE, "%.*s", (int)(len - (dash - base) - 1), dash + 1);
    } else {
        snprintf(name, LINE, "%.*s", (int)len, base);
    }
    return 1;
}

/* /gnu/store/0123...xyz-grep-3.11/bin/grep  ->  item /gnu/store/0123...xyz-grep-3.11, name grep, version 3.11 */
// store_item(): if the real path starts with /gnu/store/, keep just the first folder after it
// (that's the store item), then let store_name() split it. Otherwise do nothing.
static void store_item(struct place *p)
{
    const char *store = "/gnu/store/";
    const char *base, *end;

    if (strncmp(p->guest, store, strlen(store)) != 0)
        return;
    base = p->guest + strlen(store);
    end = strchr(base, '/');
    snprintf(p->item, sizeof p->item, "%s%.*s", store, end ? (int)(end - base) : (int)strlen(base), base);
    store_name(p->item, p->name, p->version);
}

/* /pieces/curl-8.17.0/bin/curl  ->  item /pieces/curl-8.17.0, and its note's name and version */
// piece_item(): if the real path is inside the pieces folder (/pieces/...), the first folder after
// /pieces is the piece (like curl-8.17.0). Its note gives the proper name and version.
// "ours" is set to 1 even when the note is missing, so the file still counts as one of our pieces.
// For a path in a save, the note is read from inside that save (root = /saves/NAME).
static void piece_item(struct place *p)
{
    size_t len = strlen(S.pieces);
    const char *base, *end;
    char root[PATH] = "", folder[LINE];
    struct note n;

    if (strncmp(p->guest, S.pieces, len) != 0 || p->guest[len] != '/')
        return;
    base = p->guest + len + 1;
    end = strchr(base, '/');
    snprintf(folder, sizeof folder, "%.*s", end ? (int)(end - base) : (int)strlen(base), base);
    snprintf(p->item, sizeof p->item, "%s/%s", S.pieces, folder);
    if (p->save[0])
        save_path(root, p->save);
    if (note_read(root, folder, &n) == 0) {
        snprintf(p->name, sizeof p->name, "%s", n.name);
        snprintf(p->version, sizeof p->version, "%s", n.version);
    }
    p->ours = 1;
}

/* Fill in P for PATH. Returns 0 when the file was found. */
// place_find(): two cases.
// If PATH starts with the saves folder (/saves/NAME/...): the save's name is the next folder,
// the rest is followed INSIDE that save (guest = the path as that save sees it; host = the same file on this disk).
// Otherwise: it's on the running system, so realpath() follows the links normally.
// Then both owners are checked (Guix store, then our pieces).
// Note: the path is compared as typed, so it must be written the same way as the saves setting (e.g. /saves/...).
int place_find(const char *path, struct place *p)
{
    size_t saves_len = strlen(S.saves);
    char real[PATH];

    memset(p, 0, sizeof *p);

    /* Inside a save: /saves/NAME/rest is followed inside /saves/NAME. */
    if (realpath(S.saves, real) && strncmp(path, S.saves, saves_len) == 0 && path[saves_len] == '/') {
        const char *name = path + saves_len + 1, *rest = strchr(name, '/');
        char root[PATH];
        snprintf(p->save, sizeof p->save, "%.*s", rest ? (int)(rest - name) : (int)strlen(name), name);
        save_path(root, p->save);
        if (inside(root, rest ? rest : "/", p->guest) != 0)
            return fail("%s isn't in the save '%s'", rest ? rest : "/", p->save);
        // host = the save's folder + the path inside it ("/" alone adds nothing, so no double slash).
        snprintf(p->host, sizeof p->host, "%s%s", root, strcmp(p->guest, "/") ? p->guest : "");
    } else {
        /* On the running system: just follow the links. */
        if (!realpath(path, real))
            return fail("there's nothing at %s", path);
        snprintf(p->guest, sizeof p->guest, "%s", real);
        snprintf(p->host, sizeof p->host, "%s", real);
    }
    store_item(p);
    piece_item(p);
    return 0;
}
