/* map.c: the whole map in one list: every program in the system, biggest first.
     mask map          the running system (with Guix: everything the system needs, and nothing else)
     mask map SAVE     everything in a save's store
   For each program: its size on disk, its version, how many lines of code it is (once its source has been
   fetched with mask source), and whether it's closed (firmware). Pieces Guix makes that aren't programs
   (profiles, settings, boot files) are added up on one line. This is the list for deciding what to cut. */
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

/* ---- sizes ---- */
static long long walked;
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
static int closed(const char *name)
{
    return strstr(name, "firmware") || strstr(name, "microcode");
}

/* One store item: add it to its program, or to "made by Guix". */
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

static void human(char *out, long long b)
{
    const char *unit = "B KBMBGBTB";
    double v = (double)b;
    int u = 0;
    while (v >= 1024 && u < 4) v /= 1024, u++;
    snprintf(out, 16, u ? "%.1f %.2s" : "%.0f %.1s", v, unit + u * 2);
}

static int biggest_first(const void *a, const void *b)
{
    long long x = ((const struct prog *)a)->bytes, y = ((const struct prog *)b)->bytes;
    return (x < y) - (x > y);
}

/* Gather every program: of a save (SAVE given) or of the running system. Returns 0 when there's a store. */
static int collect(const char *save)
{
    static char root[PATH];
    count = 0, other_bytes = other_items = 0;
    if (save) {                                        /* a save */
        if (save_find(save, root, "mask map [SAVE]"))
            return 1;
        prefix = root;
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

int cmd_map(int argc, char **argv)
{
    char size[16];
    long long total = 0, lines_total = 0;
    int counted = 0, shut = 0;

    if (collect(argc > 1 ? argv[1] : NULL))
        return 1;
    qsort(progs, count, sizeof *progs, biggest_first);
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
   pieces.txt lines:  id | what it does | now | later | needs | guix: name,name
   For each piece, the Guix programs behind it are found on this system (or the save): version and size.
   So every pre-made piece is on the map, and the "later" column says what it can be swapped for. */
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
    if (n < 4)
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
    printf("       later: %s\n", field[3]);
}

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
