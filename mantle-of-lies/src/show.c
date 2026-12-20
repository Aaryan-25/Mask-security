/* show.c: the rooms, for people and for Lantern (--rows: lines for a Lantern live page).
     mask rooms [--rows]     every piece and its room: type, network, usb, shared (from rooms.conf)
     mask refused [--rows]   the newest refusals from the log, newest first (20)          */
// HOW THIS FILE FITS IN: prints the rules for people (and for Lantern with --rows).
// Uses rooms_load/room_of (rooms.c) and pieces_each (pieces.c).
#include <stdio.h>
#include <string.h>
#include "../../where-is-my-eye/src/mask.h"

// rows is 1 when --rows was given; one() and cmd_refused read it.
static int rows;

// room_words(): one short sentence for a room. Pieces with no room only show if they're read-only;
// pieces in a room show their three switches. Also used by mask map.
void room_words(const struct room *r, char *out, int size)
{
    if (!r->room)
        snprintf(out, size, "%s: no room%s", r->type, r->readonly ? " (read-only)" : "");
    else
        snprintf(out, size, "%s: network %s, usb %s, shared %s", r->type,
                 r->network ? "on" : "off", r->usb ? "on" : "off", r->shared ? "yes" : "no");
}

// one(): called for every piece by pieces_each: work out its room and print one line
// (Lantern's format "show|NAME|WORDS||WHAT" with --rows).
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

// cmd_refused(): read the whole refusal log, keeping only the last 20 lines in a ring
// (line number % 20 picks the slot, so newer lines overwrite older ones). Then print them newest first.
// With --rows, each line is split at " refused: " into "who/when" and "what was refused".
// If the log is missing or empty, it says nothing was refused yet.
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
