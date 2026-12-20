/* list.c: every save, one per line.
   With --rows it prints lines for a Lantern live page instead:  action|NAME|VALUE|NAME|HELP */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../mask.h"

/* Sort names alphabetically; quick saves sort by time because their names are dates. */
static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

int cmd_list(int argc, char **argv)
{
    int rows = argc > 1 && strcmp(argv[1], "--rows") == 0;
    char *names[1024];
    int count = 0;
    struct dirent *e;
    DIR *d = opendir(S.saves);

    if (!d)
        return fail("no saves yet: %s is missing (run  mask setup  first)", S.saves);

    /* Collect the saves: folders with a good name (valid_name skips the .conf files). */
    while ((e = readdir(d)) != NULL && count < 1024) {
        char path[PATH];
        struct stat st;
        save_path(path, e->d_name);
        if (valid_name(e->d_name) && stat(path, &st) == 0 && S_ISDIR(st.st_mode))
            names[count++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, count, sizeof names[0], by_name);

    if (count == 0 && !rows)
        say("no saves yet: make one with  mask save NAME");

    for (int i = 0; i < count; i++) {
        struct save_conf c;
        char path[PATH], mark[32] = "";
        save_path(path, names[i]);
        conf_read(names[i], &c);
        if (is_running(path))                strcat(mark, " (running)");
        if (strcmp(names[i], S.keep) == 0)   strcat(mark, " (kept)");

        if (rows)
            printf("action|%s|%s%s|%s|Made %s. Enter loads it.\n",
                   names[i], c.load, mark, names[i], c.made);
        else
            printf("%-28s %-6s network %-3s  usb %-3s  size %-5s  %s%s\n", names[i],
                   c.load, c.network, c.usb, c.size, c.made, mark);
        free(names[i]);
    }
    return 0;
}
