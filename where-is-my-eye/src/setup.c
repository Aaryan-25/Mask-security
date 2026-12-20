/* setup.c: the first time. Makes the place saves live, and turns on space limits. */
#include <stddef.h>
#include "mask.h"

int cmd_setup(int argc, char **argv)
{
    (void)argc, (void)argv;

    /* Saves live in their own btrfs subvolume, so a save never contains the other saves. */
    if (!exists(S.saves) && run("btrfs", "subvolume", "create", S.saves, NULL))
        return fail("could not make %s (is it on a btrfs disk? are you root?)", S.saves);

    /* Space limits need btrfs quotas, turned on once. */
    if (run("btrfs", "quota", "enable", S.saves, NULL))
        return fail("could not turn on space limits");

    say("ready: saves live in %s", S.saves);
    return 0;
}
