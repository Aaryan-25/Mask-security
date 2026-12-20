/* setup.c: the first time. Makes the place saves live, and turns on space limits. */
#include <stddef.h>
#include "mask.h"

// mask setup: run once on a new system. Order: make the saves folder, then turn on space limits.
// It depends on btrfs being installed and on the disk being btrfs; it needs root.
// It's safe to run again: an existing saves folder is left alone.
int cmd_setup(int argc, char **argv)
{
    (void)argc, (void)argv;

    /* Saves live in their own btrfs subvolume, so a save never contains the other saves. */
    // If the saves folder isn't there yet, make it as a btrfs subvolume (a folder btrfs can snapshot by itself).
    // If it already exists, skip making it. If making it fails, stop with a hint about why.
    if (!exists(S.saves) && run("btrfs", "subvolume", "create", S.saves, NULL))
        return fail("could not make %s (is it on a btrfs disk? are you root?)", S.saves);

    /* Space limits need btrfs quotas, turned on once. */
    // Quotas are btrfs's way of counting and limiting space; "mask save --size" and "mask set size" need them.
    if (run("btrfs", "quota", "enable", S.saves, NULL))
        return fail("could not turn on space limits");

    say("ready: saves live in %s", S.saves);
    return 0;
}
