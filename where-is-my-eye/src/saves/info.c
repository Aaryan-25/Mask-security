/* info.c: one save: its permissions and the space it really uses. */
// HOW THIS FILE FITS IN: "mask info NAME": prints the save's permissions file as it is, says if it's running,
// then asks btrfs how much space it uses.
#include <stdio.h>
#include "../mask.h"

int cmd_info(int argc, char **argv)
{
    char path[PATH], conf[PATH], line[LINE];
    FILE *f;

    if (save_find(argc > 1 ? argv[1] : NULL, path, "mask info NAME"))
        return 1;

    /* Its permissions file, as written. */
    conf_path(conf, argv[1]);
    // If the permissions file opens, copy it to the screen line by line; if not, say the defaults apply
    // (the same defaults conf_defaults() in conf.c gives).
    f = fopen(conf, "r");
    if (f) {
        while (fgets(line, sizeof line, f))
            fputs(line, stdout);
        fclose(f);
    } else {
        say("(no permissions file: the safe defaults apply)");
    }
    // If this save is the running system, add a line saying so; otherwise this prints an empty line.
    say("%s", is_running(path) ? "\nThis save is running now." : "");

    /* Space: btrfs counts what's shared with other saves and what's only its own. */
    // The last step's result (0 or not) becomes the command's result.
    return run("btrfs", "filesystem", "du", "-s", path, NULL);
}
