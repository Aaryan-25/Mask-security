/* main.c: read the command and hand it to the file that does that job. */
#include <stdio.h>
#include <string.h>
#include "mask.h"

static int usage(void)
{
    puts("mask: saves for your system, like game saves.\n"
         "\n"
         "  mask save [NAME] [--from SAVE] [--size 20G]   make a save (no name: a quick save)\n"
         "  mask list                                     every save\n"
         "  mask info NAME                                one save: permissions and space used\n"
         "  mask set NAME KEY VALUE                       change a permission\n"
         "  mask load NAME                                load it (boot it, or a sealed room)\n"
         "  mask room NAME [--keep]                       run it in a sealed QEMU room\n"
         "  mask delete NAME                              remove it\n"
         "  mask setup                                    first time: make the saves place\n"
         "\n"
         "  mask where FILE                               the map: what a file is, where it came from\n"
         "  mask source FILE                              fetch the source of the program a file belongs to\n"
         "  mask changes SAVE [OTHER]                     every file made, changed, moved or deleted since SAVE\n"
         "  mask map [SAVE]                               every program in the system, biggest first\n"
         "  mask pieces [SAVE]                            every piece of the OS, and what it is now\n"
         "\n"
         "  mask task [show]                              show Claude's task, and run it if you say y\n"
         "  mask report [FILE] | setup                    send a report to your reports repo (setup: the token)\n"
         "\n"
         "  -n   only show what would run   -v   show each command as it runs   -y   yes to every question\n"
         "\n"
         "Permission keys: load (direct, room), network (on, off), usb (on, off),\n"
         "folders (paths split by ':', or none), size (like 20G, or none).");
    return 0;
}

int main(int argc, char **argv)
{
    struct { const char *name; int (*fn)(int, char **); } commands[] = {
        { "setup",  cmd_setup  }, { "save",   cmd_save   }, { "list", cmd_list },
        { "info",   cmd_info   }, { "set",    cmd_set    }, { "load", cmd_load },
        { "delete", cmd_delete }, { "room",   cmd_room   }, { "where", cmd_where },
        { "source", cmd_source }, { "changes", cmd_changes }, { "task", cmd_task },
        { "map", cmd_map }, { "pieces", cmd_pieces },
        { "report", cmd_report },
    };

    /* -n and -y can come before the command. */
    while (argc > 1 && argv[1][0] == '-' && argv[1][1] && !argv[1][2]) {
        if (argv[1][1] == 'n')      dry_run = 1;
        else if (argv[1][1] == 'y') yes_to_all = 1;
        else if (argv[1][1] == 'v') verbose = 1;
        else break;
        argc--, argv++;
    }
    if (argc < 2 || strcmp(argv[1], "help") == 0 || strcmp(argv[1], "--help") == 0)
        return usage();

    settings_load();
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        if (strcmp(argv[1], commands[i].name) == 0)
            return commands[i].fn(argc - 1, argv + 1);

    fail("no command called '%s'", argv[1]);
    return usage(), 1;
}
