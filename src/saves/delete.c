/* delete.c: remove a save. The mainframe and the running save can't be removed. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../mask.h"

int cmd_delete(int argc, char **argv)
{
    char path[PATH], conf[PATH];

    if (argc < 2 || !valid_name(argv[1]))
        return fail("which save? (mask delete NAME)");
    if (strcmp(argv[1], S.keep) == 0)
        return fail("'%s' is the mainframe: it's never deleted", argv[1]);

    save_path(path, argv[1]);
    conf_path(conf, argv[1]);
    if (!exists(path))
        return fail("there's no save called '%s'", argv[1]);
    if (is_running(path))
        return fail("'%s' is running now: load another save first", argv[1]);
    if (!ask("Delete the save '%s'? This can't be undone.", argv[1]))
        return 1;

    if (run("btrfs", "subvolume", "delete", path, NULL))
        return fail("could not delete '%s'", argv[1]);
    if (!dry_run)
        unlink(conf);
    say("deleted '%s'", argv[1]);
    return 0;
}
