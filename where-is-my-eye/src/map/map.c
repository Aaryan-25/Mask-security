/* map.c: the whole map in one list: every program in the system, biggest first.
     mask map          the running system (with Guix: everything the system needs, and nothing else)
     mask map SAVE     everything in a save's store
   For each program: its size on disk, its version, how many lines of code it is (once its source has been
   fetched with mask source), and whether it's closed (firmware). Pieces Guix makes that aren't programs
   (profiles, settings, boot files) are added up on one line. This is the list for deciding what to cut. */
// HOW THIS FILE FITS IN: "mask map" and "mask pieces". Both first call collect() to build one list
// of programs (progs) with their sizes. Two sources feed that list:
// our own pieces (pieces.c's pieces_each + their notes), or, without /pieces, the Guix store.
// mask map on our own pieces also uses rooms.c (types) to group them, and checks each "needs:" link.
// The list lives in file-wide variables (progs, count ...) shared by the functions below.
#include <ftw.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

struct prog { char name[LINE], version[LINE]; long long bytes; int closed; };
static struct prog *progs;
static int count, room;
static long long other_bytes, other_items;
static const char *prefix;          /* where the store is on this disk: "" for the running system, or the save */
static int ours;                    /* 1: the map came from our own pieces (/pieces), not Guix */

/* A piece of our own map: its folder's size, its name and version from its note. */
static void add_prog(const char *name, const char *version, long long bytes);
static long long size_of(const char *path);
// our_piece(): called by pieces_each for every piece: measure its folder and add it to the list.
static void our_piece(const struct note *n, void *data)
{
    char host[PATH];
    (void)data;
    snprintf(host, sizeof host, "%s%s/%s", prefix, S.pieces, n->folder);
    add_prog(n->name, n->version, size_of(host));
}

/* ---- sizes ---- */
static long long walked;
// size_of(): nftw walks every file under PATH and calls add_size for each; add_size adds up the
// blocks really used on disk (st_blocks counts 512-byte blocks). FTW_PHYS = don't follow links,
// so a link isn't counted as the big thing it points to.
static int add_size(const char *path, const struct stat *st, int kind, struct FTW *ftw)
{
    (void)path, (void)kind, (void)ftw;
    walked += (long long)st->st_blocks * 512;
    return 0;
}
static long long size_of(const char *path)
{
    walked = 0;
    nftw(path, add_size, 32, FTW_PHYS);
    return walked;
}

/* Closed: firmware and microcode, which come as blobs, not code. */
// closed(): a simple name check: anything named "firmware" or "microcode" is a closed blob (no readable code).
static int closed(const char *name)
{
    return strstr(name, "firmware") || strstr(name, "microcode");
}

/* One store item: add it to its program, or to "made by Guix". */
// item(): one Guix store path. Skip lines that aren't store paths and ".drv" build recipes.
// Measure it; if store_name finds a name AND a version it's a program (add_prog), otherwise its size
// goes into the "made by Guix" heap (profiles, settings, boot files).
static void item(const char *line, void *data)
{
    char name[LINE], version[LINE], host[PATH];
    size_t len = strlen(line);
    (void)data;

    if (strncmp(line, "/gnu/store/", 11) != 0 || (len > 4 && strcmp(line + len - 4, ".drv") == 0))
        return;
    snprintf(host, sizeof host, "%s%s", prefix, line);
    long long bytes = size_of(host);

    if (!store_name(line, name, version) || !version[0]) {
        other_bytes += bytes, other_items++;
        return;
    }
    add_prog(name, version, bytes);
}

// add_prog(): if the same name+version is already in the list, just add the bytes to it
// (one program can be several store items). Otherwise add a new row, first doubling the list's room
// when it's full (starting at 256 rows).
static void add_prog(const char *name, const char *version, long long bytes)
{
    for (int i = 0; i < count; i++)
        if (!strcmp(progs[i].name, name) && !strcmp(progs[i].version, version)) {
            progs[i].bytes += bytes;
            return;
        }
    if (count == room) {
        room = room ? room * 2 : 256;
        progs = realloc(progs, room * sizeof *progs);
    }
    struct prog *p = &progs[count++];
    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->version, sizeof p->version, "%s", version);
    p->bytes = bytes;
    p->closed = closed(name);
}

/* A save, or a system without Guix's own tools: every item in its /gnu/store folder. */
// every_item(): the fallback: list every folder in ROOT/gnu/store and treat each as one item.
static void every_item(const char *root)
{
    char store[PATH], path[PATH];
    struct dirent *e;
    DIR *d;

    snprintf(store, sizeof store, "%s/gnu/store", root);
    d = opendir(store);
    if (!d)
        return;
    while ((e = readdir(d)) != NULL)
        if (e->d_name[0] != '.') {
            snprintf(path, sizeof path, "/gnu/store/%s", e->d_name);
            item(path, NULL);
        }
    closedir(d);
}

// human(): turn bytes into a short size: divide by 1024 until it's below 1024 (at most up to TB).
// unit holds the unit names two letters each ("B ", "KB", "MB" ...); unit + u*2 picks the right pair.
static void human(char *out, long long b)
{
    const char *unit = "B KBMBGBTB";
    double v = (double)b;
    int u = 0;
    while (v >= 1024 && u < 4) v /= 1024, u++;
    snprintf(out, 16, u ? "%.1f %.2s" : "%.0f %.1s", v, unit + u * 2);
}

// biggest_first(): the sort rule for qsort: a bigger program comes before a smaller one.
static int biggest_first(const void *a, const void *b)
{
    long long x = ((const struct prog *)a)->bytes, y = ((const struct prog *)b)->bytes;
    return (x < y) - (x > y);
}

/* Gather every program: of a save (SAVE given) or of the running system. Returns 0 when there's a store. */
// collect(): order of tries:
// 1. pick the root: the save's folder, or the running system ("" , or the 'from' setting if it isn't "/").
// 2. if there's a pieces folder, the map is our own pieces: stop here (ours = 1).
// 3. a save without pieces: every item in its store.
// 4. the running system without pieces: ask Guix for exactly what the running system needs;
// if guix isn't there or gives nothing, fall back to every item in the store.
// 5. still nothing at all: there's no map here.
static int collect(const char *save)
{
    static char root[PATH];
    count = 0, other_bytes = other_items = 0, ours = 0;
    if (save) {
        if (save_find(save, root, "mask map [SAVE]"))
            return 1;
    } else {
        snprintf(root, sizeof root, "%s", strcmp(S.from, "/") ? S.from : "");
    }
    prefix = root;
    if (pieces_each(root, our_piece, NULL) >= 0)      /* our own pieces: the map is their notes */
        return ours = 1, 0;
    if (save) {                                        /* a save */
        every_item(root);
    } else {                                           /* the running system */
        char *ask[] = { "guix", "gc", "--requisites", "/run/current-system", NULL };
        prefix = strcmp(S.from, "/") ? S.from : "";
        if (run_lines(ask, item, NULL) != 0 || count == 0) {
            count = 0, other_bytes = other_items = 0;
            every_item(prefix);                        /* no Guix tools here: the whole store */
        }
    }
    if (count == 0 && other_items == 0)
        return fail("no Guix store here (/gnu/store): the map needs Guix");
    return 0;
}

/* Our own map: how the pieces are glued together, and any link to a piece that isn't here. */
static int missing;
// link_list(): print one list of piece names. If CHECK is 1, each name must exist as a folder in /pieces;
// any that doesn't is marked (MISSING) and counted. "built with" isn't checked (it's baked in already).
static void link_list(const char *label, const char *list, int check)
{
    char copy[LINE];
    int n = 0;
    snprintf(copy, sizeof copy, "%s", list);
    printf("      %-12s", label);
    for (char *w = strtok(copy, " "); w; w = strtok(NULL, " "), n++) {
        int here = !check || piece_here(prefix, w);
        printf("%s%s%s", n ? ", " : "", w, here ? "" : " (MISSING)");
        missing += !here;
    }
    printf("%s\n", n ? "" : "(nothing)");
}
// glue(): one piece's block: what it is, its room (from rooms.conf), and its needs / built-with lists.
static void glue(const struct note *n, void *data)
{
    (void)data;
    printf("  %s%s%s\n", n->folder, n->what[0] ? ": " : "", n->what);
    if (!n->version[0] && !n->what[0] && !n->needs[0])
        printf("      (no note: this piece isn't fully on the map)\n");
    {
        struct room r;
        char words[LINE];
        room_of(n->name, &r);
        room_words(&r, words, sizeof words);
        printf("      %-12s%s\n", "room:", words);
    }
    link_list("needs:", n->needs, 1);                  /* while running: must be here */
    link_list("built with:", n->built_with, 0);        /* baked inside it while building */
}
// links(): total size, then glue() for every piece. Ends with 1 (an error) if any link is missing,
// so a test or script can tell.
static int links(void)
{
    char size[16];
    long long total = 0;
    for (int i = 0; i < count; i++)
        total += progs[i].bytes;
    human(size, total);
    printf("\n%d pieces, %s in all.\n\nHow they're glued together:\n", count, size);
    missing = 0;
    pieces_each(prefix, glue, NULL);
    if (missing)
        printf("\n%d link(s) point to a piece that isn't here.\n", missing);
    else
        printf("\nEvery link points to a piece that's here.\n");
    return missing ? 1 : 0;
}

/* Our own pieces, one section per type, biggest first in each; then how they're glued together. */
// by_type(): read rooms.conf (inside the save if it's a save), get the list of types in its order,
// and for each type print the pieces of that type (the list is already biggest first).
// A section's heading is printed only before its first piece (shown++), so empty types don't show.
// Then links() adds the glue section.
static int by_type(void)
{
    char types[32][32], size[16];
    struct room r;
    int ntypes;

    rooms_load(prefix);
    ntypes = rooms_types(types, 32);
    for (int t = 0; t < ntypes; t++) {
        int shown = 0;
        for (int i = 0; i < count; i++) {
            struct prog *p = &progs[i];
            long long lines = lines_known(p->name, p->version);
            room_of(p->name, &r);
            if (strcmp(r.type, types[t]))
                continue;
            if (!shown++)
                printf("%s== %s%s\n%9s  %-28s %-14s %s\n", t ? "\n" : "", types[t],
                       strcmp(types[t], "unknown") ? "" : " (not in rooms.conf: locked down)",
                       "size", "piece", "version", "lines of code");
            human(size, p->bytes);
            printf("%9s  %-28s %-14s ", size, p->name, p->version);
            if (p->closed) printf("closed (no code to read)\n");
            else if (lines >= 0) printf("%lld\n", lines);
            else printf("-\n");
        }
    }
    return links();
}

// cmd_map(): collect, sort biggest first; for our own pieces hand over to by_type().
// For Guix: one row per program (size, name, version, then "closed", its line count, or "-"
// if mask source was never run on it), then the "made by Guix" heap, then the totals.
int cmd_map(int argc, char **argv)
{
    char size[16];
    long long total = 0, lines_total = 0;
    int counted = 0, shut = 0;

    if (collect(argc > 1 ? argv[1] : NULL))
        return 1;
    qsort(progs, count, sizeof *progs, biggest_first);
    if (ours)                                          /* our own pieces: grouped by type (rooms.conf) */
        return by_type();
    printf("%9s  %-28s %-14s %s\n", "size", "program", "version", "lines of code");
    for (int i = 0; i < count; i++) {
        struct prog *p = &progs[i];
        long long lines = lines_known(p->name, p->version);
        human(size, p->bytes);
        printf("%9s  %-28s %-14s ", size, p->name, p->version);
        if (p->closed) printf("closed (no code to read)\n");
        else if (lines >= 0) printf("%lld\n", lines);
        else printf("-\n");
        total += p->bytes;
        shut += p->closed;
        if (lines >= 0) lines_total += lines, counted++;
    }
    human(size, other_bytes);
    printf("%9s  %-28s %lld pieces (profiles, settings, boot files)\n", size, "(made by Guix)", other_items);
    human(size, total + other_bytes);
    printf("\n%d programs, %s in all; %d closed. Lines counted for %d (%lld lines): "
           "mask source on a file of a program counts its lines.\n", count, size, shut, counted, lines_total);
    return 0;
}

/* ---- mask pieces [SAVE]: every piece of the OS (pieces.txt), with what is installed for it now ----
   pieces.txt lines:  id | what it does | now | needs | guix: name,name
   For each piece, the Guix programs behind it are found on this system (or the save): version and size.
   So every pre-made piece is on the map, ready to be read or swapped one day. */
// show_piece(): one line of pieces.txt: "id | what | now | needs | guix: a,b".
// Split at '|', trim spaces; the field starting "guix: " is kept apart. Fewer than 3 fields: skip.
// If there's a guix list, look up each name in the collected programs and print its version and size,
// or "(not on this system)". Without one, print the "now" field as written.
static void show_piece(char *line)
{
    char *field[8] = { 0 }, *guix = NULL, size[16];
    int n = 0, found = 0;

    for (char *f = strtok(line, "|"); f && n < 8; f = strtok(NULL, "|")) {
        while (*f == ' ') f++;
        char *e = f + strlen(f);
        while (e > f && (e[-1] == ' ' || e[-1] == '\n')) *--e = '\0';
        if (!strncmp(f, "guix: ", 6)) guix = f + 6; else field[n++] = f;
    }
    if (n < 3)
        return;
    printf("%-4s %s\n", field[0], field[1]);
    if (guix) {
        printf("       now:   ");
        for (char *g = strtok(guix, ","); g; g = strtok(NULL, ",")) {
            int here = 0;
            for (int i = 0; i < count; i++)
                if (!strcmp(progs[i].name, g)) {
                    human(size, progs[i].bytes);
                    printf("%s%s %s (%s)", found++ ? ", " : "", g, progs[i].version, size);
                    here = 1;
                    break;
                }
            if (!here) printf("%s%s (not on this system)", found++ ? ", " : "", g);
        }
        printf("\n");
    } else {
        printf("       now:   %s\n", field[2]);
    }
}

// cmd_pieces(): the list file is $MASK_PIECES (tests) or /etc/golem/pieces.txt.
// Lines starting "## " become headings, other '#' lines are notes, lines with " | " are pieces.
int cmd_pieces(int argc, char **argv)
{
    const char *file = getenv("MASK_PIECES") ? getenv("MASK_PIECES") : "/etc/golem/pieces.txt";
    char line[LINE];
    FILE *f;

    if (collect(argc > 1 ? argv[1] : NULL))
        return 1;
    if (!(f = fopen(file, "r")))
        return fail("no list of pieces at %s", file);
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "## ", 3)) printf("\n== %s", line + 3);
        else if (line[0] != '#' && strstr(line, " | ")) show_piece(line);
    }
    fclose(f);
    printf("\nSee one: mask where FILE, mask source FILE. Swap one: change it in /etc/config.scm, then reconfigure.\n");
    return 0;
}
