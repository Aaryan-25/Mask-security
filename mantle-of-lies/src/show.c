/* show.c: the rooms, for people and for Lantern (--rows: lines for a Lantern live page).
     mask rooms [--rows]     every piece and its room: type, network, usb, shared (from rooms.conf)
     mask refused [--rows]   the newest refusals from the log, newest first (20)          */
#include <stdio.h>
#include <string.h>
#include "../../where-is-my-eye/src/mask.h"

static int rows;

void room_words(const struct room *r, char *out, int size)
{
    if (!r->room)
        snprintf(out, size, "%s: no room%s", r->type, r->readonly ? " (read-only)" : "");
    else
        snprintf(out, size, "%s: network %s, usb %s, shared %s", r->type,
                 r->network ? "on" : "off", r->usb ? "on" : "off", r->shared ? "yes" : "no");
}

static void one(const struct note *n, void *data)
{
    struct room r;
    char words[LINE];
    (void)data;
    room_of(n->name, &r);
    room_words(&r, words, sizeof words);
    if (rows) printf("show|%s|%s||%s\n", n->name, words, n->what);
    else printf("  %-20s %s\n", n->name, words);
}

int cmd_rooms(int argc, char **argv)
{
    rows = argc > 1 && !strcmp(argv[1], "--rows");
    rooms_load("");
    if (pieces_each("", one, NULL) < 0)
        return fail("no %s here: this system has no pieces on the map", S.pieces);
    if (!rows) printf("\nThe rules: %s (a piece not in it is unknown: locked down)\n", S.rooms);
    return 0;
}

int cmd_refused(int argc, char **argv)
{
    static char line[20][LINE];
    char buf[LINE];
    int count = 0;
    FILE *f;

    rows = argc > 1 && !strcmp(argv[1], "--rows");
    rooms_load("");
    if (!(f = fopen(rooms_log(), "r")))
        return rows ? printf("show|nothing refused yet||||\n"), 0 : (say("nothing refused yet"), 0);
    while (fgets(buf, sizeof buf, f)) {                /* keep the newest 20 */
        buf[strcspn(buf, "\n")] = '\0';
        snprintf(line[count % 20], LINE, "%s", buf);
        count++;
    }
    fclose(f);
    for (int i = count - 1; i >= 0 && i >= count - 20; i--) {
        char *l = line[i % 20], *what = strstr(l, " refused: ");
        if (rows && what) { *what = '\0'; printf("show|%s|%s||\n", l, what + 10); }
        else printf("%s\n", l);
    }
    if (!count) rows ? printf("show|nothing refused yet||||\n") : say("nothing refused yet");
    return 0;
}
