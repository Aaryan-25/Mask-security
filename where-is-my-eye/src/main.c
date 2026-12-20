/* main.c: read the command and hand it to the file that does that job. */
// HOW THIS FILE FITS IN: this is where the program starts (main). It does no real work itself:
// it reads the first word you typed and hands the rest to the command's own file (see mask.h for the list).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mask.h"

// usage(): prints the help text. Shown for "mask", "mask help", "mask --help", or an unknown command.
// It only prints; changing the text here changes nothing else.
static int usage(void)
{
    puts("mask: saves for your system, like game saves.\n"
         "\n"
         "  mask save [NAME] [--from SAVE] [--size 20G]   make a save (no name: a quick save)\n"
         "  mask list                                     every save\n"
         "  mask info NAME                                one save: permissions and space used\n"
         "  mask set NAME KEY VALUE                       change a permission\n"
         "  mask load NAME                                load it (it boots next)\n"
         "  mask delete NAME                              remove it\n"
         "  mask room NAME [--keep]                       start a save as a sealed computer (QEMU: mask get qemu)\n"
         "  mask setup                                    first time: make the saves place\n"
         "\n"
         "  mask where FILE                               the map: what a file is, where it came from\n"
         "  mask source FILE                              fetch the source of the program a file belongs to\n"
         "  mask changes SAVE [OTHER]                     every file made, changed, moved or deleted since SAVE\n"
         "  mask map [SAVE]                               every program in the system, biggest first\n"
         "  mask pieces [SAVE]                            every piece of the OS, and what it is now\n"
         "  mask get NAME [--here]                        get a piece built on GitHub, into its folder\n"
         "  mask hardware [--rows]                        every device, and whether our build has its driver\n"
         "  mask run PROGRAM [ARGS]                       run a program in its room (only what it may touch)\n"
         "  mask rooms [--rows]                           every piece's room (type, network, usb, shared)\n"
         "  mask refused [--rows]                         the newest refusals\n"
         "  mask strays [SAVE]                            files no piece owns (off the map)\n"
         "  mask breaks NAME [SAVE]                       which pieces need NAME (what breaks if it's swapped)\n"
         "\n"
         "\n"
         "  -n   only show what would run   -v   show each command as it runs   -y   yes to every question\n"
         "\n"
         "Permission keys: load (direct, room), network (on, off), usb (on, off),\n"
         "folders (paths split by ':', or none), size (like 20G, or none).");
    return 0;
}

/* mask get, mask hardware: Simple Trick's scripts (mask-get, mask-hardware), installed next to mask. */
// simple_trick(): "mask get" and "mask hardware" are separate shell scripts (simple-trick/ folder).
// This swaps the mask program for that script (execvp = "replace me with that program").
// If the swap works, this function never returns. If it returns, the script wasn't found, so we say so.
static int simple_trick(const char *script, char **argv)
{
    argv[0] = (char *)script;
    execvp(script, argv);
    return fail("%s isn't installed (it comes with Mask: simple-trick/%s)", script, script);
}
static int cmd_get(int argc, char **argv)      { (void)argc; return simple_trick("mask-get", argv); }
static int cmd_hardware(int argc, char **argv) { (void)argc; return simple_trick("mask-hardware", argv); }

// main(): the order of work is
// 1. if mask was started under another name (a link in /rooms), run that program in its room;
// 2. read the -n / -y / -v switches;
// 3. show help if there's no command;
// 4. load the settings, then find the command by name and run it.
int main(int argc, char **argv)
{
    /* Started under a program's name (a link in /rooms): run that program in its room. */
    // "me" is the name mask was started as, without the folder (/rooms/curl -> curl).
    const char *me = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
    // If that name is not "mask" (and doesn't start with "mask-"), then a link like /rooms/curl started us.
    // So we pretend the person typed "mask run curl ARGS..." and pass it to cmd_run (Mantle of Lies).
    // This is how every program in /rooms gets fenced in automatically.
    if (strcmp(me, "mask") && strncmp(me, "mask-", 5)) {
        static char bin[PATH];
        char **run_argv = calloc(argc + 2, sizeof *run_argv);
        settings_load();
        snprintf(bin, sizeof bin, "%s", me);
        run_argv[0] = "run", run_argv[1] = bin;
        for (int i = 1; i < argc; i++) run_argv[i + 1] = argv[i];
        return cmd_run(argc + 1, run_argv);
    }
    // The command table: each word you can type, next to the function that does it.
    // To add a new command: write its cmd_ function, list it in mask.h, and add one pair here.
    struct { const char *name; int (*fn)(int, char **); } commands[] = {
        { "setup",  cmd_setup  }, { "save",   cmd_save   }, { "list", cmd_list },
        { "info",   cmd_info   }, { "set",    cmd_set    }, { "load", cmd_load },
        { "delete", cmd_delete }, { "where", cmd_where },
        { "source", cmd_source }, { "changes", cmd_changes }, 
        { "map", cmd_map }, { "pieces", cmd_pieces }, { "breaks", cmd_breaks }, { "strays", cmd_strays }, { "run", cmd_run }, { "get", cmd_get }, { "hardware", cmd_hardware }, { "rooms", cmd_rooms }, { "room", cmd_room }, { "refused", cmd_refused },
    };

    /* -n and -y can come before the command. */
    // Loop: while the next word is a short switch like -n (a dash plus exactly one letter):
    // -n turns on dry run, -y answers yes to every question, -v shows each command it runs.
    // Any other one-letter switch stops the loop (it's left for the command to judge).
    // "argc--, argv++" drops the switch so the command word moves to the front.
    while (argc > 1 && argv[1][0] == '-' && argv[1][1] && !argv[1][2]) {
        if (argv[1][1] == 'n')      dry_run = 1;
        else if (argv[1][1] == 'y') yes_to_all = 1;
        else if (argv[1][1] == 'v') verbose = 1;
        else break;
        argc--, argv++;
    }
    if (argc < 2 || strcmp(argv[1], "help") == 0 || strcmp(argv[1], "--help") == 0)
        return usage();

    // Settings are read only now, after help, so "mask help" works even with a broken mask.conf.
    settings_load();
    // Look through the table for the typed word. If found, run that command and return its result
    // (0 = it worked). argv + 1 means the command sees its own name as the first word.
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        if (strcmp(argv[1], commands[i].name) == 0)
            return commands[i].fn(argc - 1, argv + 1);

    // No match: say so, show the help, and end with 1 (an error).
    fail("no command called '%s'", argv[1]);
    return usage(), 1;
}
