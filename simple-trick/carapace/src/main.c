/* How it fits: this is where the program starts. It does three things, in order:
     1. reads the little options -v and -y (they must come BEFORE the command word),
     2. if there's no command, or "help", prints the help,
     3. loads the settings and hands over to the matching command (task.c or report.c).
   The real work is all in the other files. */
/* main.c: carapace COMMAND ... : find the command and run it. */
#include <stdio.h>
#include <string.h>
#include "carapace.h"

/* help: print the list of commands. Returns 0 (= "all fine") so  carapace help  doesn't count as an error.
   If you add a new command, add a line here too, or people won't know it exists. */
static int help(void)
{
    puts("carapace: the door between this computer and Claude\n\n"
         "  carapace task [show]              show Claude's task, and run it only if you type y\n"
         "  carapace report [FILE] | setup    send a report to your reports repo (setup: your GitHub token, once)\n"
         "  carapace-update                   get the newest Golem (a separate script)\n\n"
         "  -v  also show each command it runs     -y  answer yes without asking");
    return 0;
}

int main(int argc, char **argv)
    /* The table of commands: a word you type, and the function that does it.
       To add a command: write cmd_NAME in its own file, list it in carapace.h, and add one { "NAME", cmd_NAME } here. */
{
    struct { const char *name; int (*run)(int, char **); } cmds[] = {
        { "task", cmd_task }, { "report", cmd_report },
    };
    /* Read options one by one. Logic: if the next word starts with "-" and is exactly 2 letters long
       (like -v), then it's an option. -v = verbose, -y = yes to all. Any other "-x" stops the reading.
       After each option, the list is shifted left by one (argv++, argc--), so argv[1] is always "the next word".
       Because of this, options written AFTER the command (carapace task -y) are NOT seen as options. */
    while (argc > 1 && argv[1][0] == '-' && argv[1][1] && !argv[1][2]) {
        if (argv[1][1] == 'v') verbose = 1;
        else if (argv[1][1] == 'y') yes_to_all = 1;
        else break;
        argv++, argc--;
    }
    /* No command typed, or "help" / "--help": show help and stop. This happens before the settings are read,
       so help works even if carapace.conf is broken. */
    if (argc < 2 || !strcmp(argv[1], "help") || !strcmp(argv[1], "--help"))
        return help();
    /* Fill the shared settings box S from /etc/carapace.conf. Must happen before any command runs,
       because github.c uses S.github and S.reports. */
    settings_load();
    /* Look for the command word in the table. If found, run it and give it the words from the command on
       (argv + 1), so inside the command argv[0] is "task" or "report" and argv[1] is what came after.
       The command's answer (0 = worked, 1 = failed) becomes the program's exit code. */
    for (size_t i = 0; i < sizeof cmds / sizeof cmds[0]; i++)
        if (!strcmp(argv[1], cmds[i].name))
            return cmds[i].run(argc - 1, argv + 1);
    /* No match: an unknown command. Exit code 1 = failure. */
    fprintf(stderr, "carapace: no command '%s' (try: carapace help)\n", argv[1]);
    return 1;
}
