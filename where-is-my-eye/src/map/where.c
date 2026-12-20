/* where.c: the map. Says what a file is and where it came from:
     from Guix   -> which program and version, how to see its recipe, how to get its source
     from you    -> text you can read, a program with no recipe (closed), or other data
   Lines are  key: value , so people and programs (like Needle's map extension) can both read them. */
// HOW THIS FILE FITS IN: "mask where FILE". Uses place_find (place.c) to learn where the file really is and
// who owns it, then note_read (pieces.c) for our own pieces, and prints "key: value" lines.
// Needle's map extension reads these lines, so renaming a key here would break it.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

/* What kind of file: folder, program (ELF), text, or data. Looks at the first bytes only. */
// kind_of(): order of checks: missing? a folder? can it be opened? Then read up to 512 bytes:
// starts with the 4 bytes "\177ELF" means a program (Linux programs all start like that);
// any zero byte means data (text never has zero bytes); otherwise text.
static const char *kind_of(const char *host)
{
    unsigned char head[512];
    struct stat st;
    size_t n;
    FILE *f;

    if (stat(host, &st) != 0)
        return "missing";
    if (S_ISDIR(st.st_mode))
        return "folder";
    f = fopen(host, "rb");
    if (!f)
        return "unreadable";
    n = fread(head, 1, sizeof head, f);
    fclose(f);
    if (n >= 4 && memcmp(head, "\177ELF", 4) == 0)
        return "program";
    for (size_t i = 0; i < n; i++)
        if (head[i] == 0)
            return "data";
    return "text";
}

// cmd_where(): find the file, work out its kind, print the common lines, then ONE of four groups:
// 1. one of our pieces (p.ours) -> everything its note says, and how to see what breaks;
// 2. a Guix program with a name -> program, version, recipe, source;
// 3. in the Guix store but no program name (profiles, settings) -> just the item;
// 4. outside both -> "your files"; a program here with no recipe is called closed / unknown origin.
int cmd_where(int argc, char **argv)
{
    struct place p;
    const char *kind;

    if (argc < 2)
        return fail("which file? (mask where FILE)");
    if (place_find(argv[1], &p))
        return 1;
    kind = kind_of(p.host);

    printf("file: %s\n", argv[1]);
    if (p.save[0])
        printf("save: %s\n", p.save);
    // Only print "really:" when the real path differs from what was typed (it went through a link, or a save).
    if (strcmp(p.guest, argv[1]) != 0)
        printf("really: %s\n", p.guest);
    printf("kind: %s\n", kind);

    if (p.ours) {
        char root[PATH] = "";
        struct note n;
        const char *folder = strrchr(p.item, '/') + 1;
        if (p.save[0])
            save_path(root, p.save);
        printf("from: our pieces\n");
        printf("piece: %s\n", folder);
        // If the piece's note is missing, say so and stop there: without the note we know nothing more.
        if (note_read(root, folder, &n) != 0) {
            printf("note: missing (%s/piece): this piece isn't fully on the map\n", p.item);
            return 0;
        }
        printf("program: %s\n", n.name);
        if (n.version[0]) printf("version: %s\n", n.version);
        if (n.what[0]) printf("does: %s\n", n.what);
        printf("made from: %s\n", n.source[0] ? n.source : "(not written down)");
        if (n.fingerprint[0]) printf("fingerprint: %s\n", n.fingerprint);
        printf("built with: %s\n", n.built_with[0] ? n.built_with : "(nothing else)");
        printf("needs: %s\n", n.needs[0] ? n.needs : "(nothing else)");
        printf("what breaks: mask breaks %s\n", n.name);
        printf("source: mask source %s\n", argv[1]);
    } else if (p.name[0]) {
        printf("from: guix\n");
        printf("program: %s\n", p.name);
        if (p.version[0])
            printf("version: %s\n", p.version);
        printf("item: %s\n", p.item);
        printf("recipe: guix edit %s\n", p.name);
        printf("source: mask source %s\n", argv[1]);
        printf("readable: yes (its source is on the map)\n");
    } else if (p.item[0]) {
        printf("from: guix\n");
        printf("item: %s\n", p.item);
        printf("readable: %s\n", strcmp(kind, "text") == 0 ? "yes" : "made by Guix, but not a program with a recipe");
    } else {
        printf("from: outside guix (your files, settings, or something downloaded)\n");
        if (strcmp(kind, "text") == 0 || strcmp(kind, "folder") == 0)
            printf("readable: yes\n");
        else if (strcmp(kind, "program") == 0)
            printf("readable: no (closed / unknown origin: a program with no recipe)\n");
        else
            printf("readable: no (data, not code)\n");
    }
    return 0;
}
