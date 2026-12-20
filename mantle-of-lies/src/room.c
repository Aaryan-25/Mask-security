/* room.c: run a save in a sealed QEMU room (Mantle of Lies), with QEMU from the piece qemu (mask get qemu).
   The room gets a throwaway copy of the save, and only what its permissions allow.
   When the room closes, the copy is deleted. With --keep, the save itself runs.
   (Different from mask run: that fences one program with the kernel; a room is a whole computer.) */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../../where-is-my-eye/src/mask.h"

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

/* The kernel's command line: the save is the root disk, shared over 9p.
   On Guix, also which system to start (gnu.system=) and its boot script (gnu.load=).
   Then the words in mask.conf's 'append' (Golem 4: init=/init golem.room console=ttyS0). */
static void make_append(char *append, const char *sys)
{
    int n = snprintf(append, LINE, "%s",
                     "root=root rootfstype=9p rootflags=trans=virtio,version=9p2000.L,msize=262144 rw");
    if (sys[0])
        n += snprintf(append + n, LINE - n, " gnu.system=%s gnu.load=%s/boot", sys, sys);
    if (S.append[0] && n < LINE)
        snprintf(append + n, LINE - n, " %s", S.append);
}

/* Find one file inside the save. With -n, a pretend save has none, so show the path as written. */
static int find(const char *root, const char *path, char *out, char *guest)
{
    if (inside(root, path, guest) != 0) {
        if (!dry_run)
            return fail("the save has nothing at /%s (see mask.conf)", path);
        snprintf(guest, PATH, "/%s", path);
    }
    snprintf(out, PATH, "%s%s", root, guest);
    return 0;
}

/* The save's own kernel and initrd, and the command line to boot them. */
static int boot_files(const char *root, char *kernel, char *initrd, char *append)
{
    char guest[PATH], sys[PATH] = "", host[PATH];

    if (find(root, S.kernel, kernel, guest))
        return 1;
    initrd[0] = '\0';
    if (S.initrd[0] && find(root, S.initrd, initrd, guest))
        return 1;
    if (S.system[0] && find(root, S.system, host, sys))
        return 1;
    make_append(append, sys);
    return 0;
}

int room_run(const char *name, const struct save_conf *c, int keep)
{
    char save[PATH], root[PATH], kernel[PATH], initrd[PATH], opt[PATH], copy[LINE];
    char append[LINE];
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
    if (!safe_path(root)) {
        result = fail("the path %s has a comma; QEMU can't use it", root);
        goto cleanup;
    }
    if (boot_files(root, kernel, initrd, append)) {
        result = 1;
        goto cleanup;
    }

    /* 2. QEMU, booting the save's own kernel with the save as its disk. */
    count = 0;
    add("qemu-system-x86_64", NULL);
    add("-name", NULL);       add("mask room: %s", name);
    add("-m", NULL);          add("%s", S.memory);
    if (strcmp(S.display, "none") == 0) {
        add("-nographic", NULL);                  /* the room's screen is this terminal */
    } else {
        add("-display", NULL); add("%s", S.display);
        add("-vga", NULL);     add("virtio", NULL);
    }
    if (access("/dev/kvm", R_OK | W_OK) == 0) {
        add("-enable-kvm", NULL);
        add("-cpu", NULL);    add("host", NULL);
    } else {
        warn("no KVM here: the room will be slow");
    }
    add("-kernel", NULL);     add("%s", kernel);
    if (initrd[0]) {
        add("-initrd", NULL); add("%s", initrd);
    }
    add("-append", NULL);     add("%s", append);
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
    if (run_argv(args))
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

    if (save_find(argc > 1 ? argv[1] : NULL, path, "mask room NAME [--keep]"))
        return 1;
    conf_read(argv[1], &c);
    return room_run(argv[1], &c, keep);
}
