/* info.c: one save: its permissions and the space it really uses. */
#include <stdio.h>
#include "../mask.h"

int cmd_info(int argc, char **argv)
{
    char path[PATH], conf[PATH], line[LINE];
    FILE *f;

    if (argc < 2 || !valid_name(argv[1]))
        return fail("which save? (mask info NAME)");
    save_path(path, argv[1]);
    if (!exists(path))
        return fail("there's no save called '%s'", argv[1]);

    /* Its permissions file, as written. */
    conf_path(conf, argv[1]);
    f = fopen(conf, "r");
    if (f) {
        while (fgets(line, sizeof line, f))
            fputs(line, stdout);
        fclose(f);
    } else {
        say("(no permissions file: the safe defaults apply)");
    }
    say("%s", is_running(path) ? "\nThis save is running now." : "");

    /* Space: btrfs counts what's shared with other saves and what's only its own. */
    return run("btrfs", "filesystem", "du", "-s", path, NULL);
}
