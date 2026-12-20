/* set.c: change one permission of a save, like  mask set homework network on */
// HOW THIS FILE FITS IN: "mask set NAME KEY VALUE". Reads the permissions (conf.c), changes one, writes them back.
#include <string.h>
#include "../mask.h"

// Order: need 3 words after "set"; check the save; read its current permissions;
// refuse to change "made"; let conf_set check the new value; for size, change the disk limit;
// and only then write the file. So if any step fails, the file stays as it was.
int cmd_set(int argc, char **argv)
{
    char path[PATH];
    struct save_conf c;

    if (argc < 4)
        return fail("mask set NAME KEY VALUE   (like: mask set homework network on)");
    if (save_find(argv[1], path, "mask set NAME KEY VALUE"))
        return 1;

    conf_read(argv[1], &c);
    if (strcmp(argv[2], "made") == 0)
        return fail("'made' is when it was made; it can't be changed");
    if (conf_set(&c, argv[2], argv[3]))
        return 1;

    /* A new size takes effect on the disk at once. */
    // If the key is size, the limit on disk must change too (btrfs understands "none" as "no limit").
    if (strcmp(argv[2], "size") == 0 && run("btrfs", "qgroup", "limit", c.size, path, NULL))
        return fail("could not change the size limit (run  mask setup  once)");

    if (conf_write(argv[1], &c))
        return 1;
    say("%s: %s = %s", argv[1], argv[2], argv[3]);
    return 0;
}
