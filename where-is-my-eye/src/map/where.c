/* where.c: the map. Says what a file is and where it came from:
     from Guix   -> which program and version, how to see its recipe, how to get its source
     from you    -> text you can read, a program with no recipe (closed), or other data
   Lines are  key: value , so people and programs (like Needle's map extension) can both read them. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

/* What kind of file: folder, program (ELF), text, or data. Looks at the first bytes only. */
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
