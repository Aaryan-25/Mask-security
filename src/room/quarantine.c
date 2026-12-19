/* quarantine.c: run a save in a sealed QEMU room.
   The room gets a throwaway copy of the save, and only what its permissions allow.
   When the room's window closes, the copy is deleted. With --keep, the save itself runs. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../mask.h"

#define MAX_ARGS 64

static char *args[MAX_ARGS];
static char words[MAX_ARGS][PATH];
static int count;

/* Add one word to QEMU's command line. */
static void add(const char *fmt, const char *value)
{
    if (count >= MAX_ARGS - 1)
        return;
    snprintf(words[count], PATH, fmt, value ? value : "");
    args[count] = words[count];
    args[++count] = NULL;
}

/* QEMU's folder option splits at commas, so a path with one can't be shared. */
static int safe_path(const char *p)
{
    return strchr(p, ',') == NULL;
}

/* Share each folder in 'folders' (split by ':') as share0, share1, ... */
static int share_folders(const char *folders)
{
    char list[PATH], opt[PATH];
    int n = 0;

    if (strcmp(folders, "none") == 0)
        return 0;
    snprintf(list, sizeof list, "%s", folders);
    for (char *f = strtok(list, ":"); f; f = strtok(NULL, ":"), n++) {
        if (!safe_path(f) || !exists(f))
            return fail("can't share the folder '%s'", f);
        snprintf(opt, sizeof opt,
                 "local,path=%s,mount_tag=share%d,security_model=mapped-xattr", f, n);
        add("-virtfs", NULL);
        add("%s", opt);
        say("shared %s as share%d (inside: mount -t 9p -o trans=virtio share%d /mnt)", f, n, n);
    }
    return 0;
}

int room_run(const char *name, const struct save_conf *c, int keep)
{
    char save[PATH], root[PATH], kernel[PATH], initrd[PATH], opt[PATH], copy[LINE];
    int result = 0;

    save_path(save, name);
    if (is_running(save))
        return fail("'%s' is running now; a room needs a save that isn't", name);

    /* 1. The room's disk: a throwaway copy, unless --keep. */
    if (keep) {
        snprintf(root, sizeof root, "%s", save);
    } else {
        snprintf(copy, sizeof copy, "room-%s-%ld", name, (long)getpid());
        save_path(root, copy);
        if (run("btrfs", "subvolume", "snapshot", save, root, NULL))
            return fail("could not make the room's copy");
    }
    if (!safe_path(root))
        return fail("the path %s has a comma; QEMU can't use it", root);

    /* 2. QEMU, booting the save's own kernel with the save as its disk. */
    count = 0;
    add("qemu-system-x86_64", NULL);
    add("-name", NULL);       add("mask room: %s", name);
    add("-m", NULL);          add("%s", S.memory);
    add("-display", NULL);    add("%s", S.display);
    add("-vga", NULL);        add("virtio", NULL);
    if (access("/dev/kvm", R_OK | W_OK) == 0) {
        add("-enable-kvm", NULL);
        add("-cpu", NULL);    add("host", NULL);
    } else {
        warn("no KVM here: the room will be slow");
    }
    snprintf(kernel, sizeof kernel, "%s/%s", root, S.kernel);
    snprintf(initrd, sizeof initrd, "%s/%s", root, S.initrd);
    add("-kernel", NULL);     add("%s", kernel);
    if (exists(initrd) || dry_run) {
        add("-initrd", NULL); add("%s", initrd);
    }
    add("-append", NULL);
    add("%s", "root=root rootfstype=9p rootflags=trans=virtio,version=9p2000.L,msize=262144 rw");
    snprintf(opt, sizeof opt, "local,path=%s,mount_tag=root,security_model=passthrough", root);
    add("-virtfs", NULL);     add("%s", opt);

    /* 3. Permissions. Off means the device simply isn't there. */
    add("-nic", NULL);
    add("%s", strcmp(c->network, "on") == 0 ? "user,model=virtio-net-pci" : "none");
    if (strcmp(c->usb, "on") == 0)
        warn("usb = on: passing USB into rooms isn't built yet, so the room has none");
    if (share_folders(c->folders)) {
        result = 1;
        goto cleanup;
    }

    say("room '%s': network %s, usb off, folders %s%s", name, c->network, c->folders,
        keep ? "" : " (a copy, deleted when closed)");
    if (!dry_run && !exists(kernel))
        result = fail("the save has no kernel at %s (set 'kernel' in mask.conf)", S.kernel);
    else if (run_argv(args))
        warn("the room ended with an error");

cleanup:
    /* 4. Close: delete the throwaway copy, and everything that happened in it. */
    if (!keep && run("btrfs", "subvolume", "delete", root, NULL))
        return fail("could not delete the room's copy at %s: delete it by hand", root);
    if (!keep)
        say("room closed; its copy is deleted");
    return result;
}

/* mask room NAME [--keep]: run any save in a room, whatever its 'load' says. */
int cmd_room(int argc, char **argv)
{
    char path[PATH];
    struct save_conf c;
    int keep = argc > 2 && strcmp(argv[2], "--keep") == 0;

    if (argc < 2 || !valid_name(argv[1]))
        return fail("which save? (mask room NAME)");
    save_path(path, argv[1]);
    if (!exists(path))
        return fail("there's no save called '%s'", argv[1]);
    conf_read(argv[1], &c);
    return room_run(argv[1], &c, keep);
}
