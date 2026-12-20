/* delete.c: remove a save. The mainframe and the running save can't be removed. */
// HOW THIS FILE FITS IN: "mask delete NAME". Uses save_find/is_running (settings.c), ask (say.c), run (run.c).
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../mask.h"

// Order of checks matters: each one stops the delete before anything is touched.
// 1. Is it the mainframe (the "keep" setting)? Never delete it.
// 2. Is it a real save? (save_find)
// 3. Is it the running system? You can't remove the floor you stand on.
// 4. Ask "are you sure?" (or -y).
// Only then delete the save, then its permissions file.
int cmd_delete(int argc, char **argv)
{
    char path[PATH], conf[PATH];

    if (argc > 1 && strcmp(argv[1], S.keep) == 0)
        return fail("'%s' is the mainframe: it's never deleted", argv[1]);
    if (save_find(argc > 1 ? argv[1] : NULL, path, "mask delete NAME"))
        return 1;
    conf_path(conf, argv[1]);
    if (is_running(path))
        return fail("'%s' is running now: load another save first", argv[1]);
    if (!ask("Delete the save '%s'? This can't be undone.", argv[1]))
        return 1;

    // Delete the save itself first. If that fails, stop, so the permissions file is kept with the save.
    if (run("btrfs", "subvolume", "delete", path, NULL))
        return fail("could not delete '%s'", argv[1]);
    // Then remove /saves/NAME.conf directly (no outside program needed). With -n, leave it.
    if (!dry_run)
        unlink(conf);
    say("deleted '%s'", argv[1]);
    return 0;
}
