/* run.c: mask run PROGRAM [ARGS]: start a program in its room (Mantle of Lies, step 2).
   The room is built from the map and rooms.conf, and the kernel's own fence (Landlock) holds it:
     it can read and run: its own piece, the pieces its note says it needs
     it can write:        its own data folder (/data/NAME), and /shared if its room allows
     network (TCP):       only if its room says network = yes
     USB:                 only if its room says usb = yes
   Anything else is refused by the kernel. After it ends, the refusals the kernel noted are written to the
   refusal log (rooms.conf [log]). Admin pieces (room = no) run as they are. -n shows the room, runs nothing. */
// HOW THIS FILE FITS IN: "mask run PROGRAM", and every program started through a /rooms link (main.c sends
// those here). It uses place_find (to check the program is one of our pieces), note_read (what it needs),
// and room_of (its switches). The fence itself is Landlock: a Linux kernel feature where a program
// gives up rights and can never get them back, and everything it starts inherits the same fence.
#define _GNU_SOURCE                      /* O_PATH */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/landlock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../../where-is-my-eye/src/mask.h"

// If the computer's kernel headers are old and don't know this name, define it here by hand.
#ifndef LANDLOCK_RESTRICT_SELF_LOG_NEW_EXEC_ON
#define LANDLOCK_RESTRICT_SELF_LOG_NEW_EXEC_ON (1U << 1)
#endif
/* The ruleset with its network part, written here so Mask builds with older kernel headers too. */
// Landlock has grown over the years; each kernel version ("ABI" number) understands more.
// These numbers are the kernel's own bit values for rights, written here so old headers still build.
// FILE_ONLY: the rights that make sense on a single file (a file can't have "make a folder" rights).
// READ: run, read files, list folders.
struct room_ruleset { unsigned long long handled_access_fs, handled_access_net, scoped; };
#define NET_BIND_TCP    (1ULL << 0)
#define NET_CONNECT_TCP (1ULL << 1)
#define FILE_ONLY (LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_READ_FILE | \
                   (1ULL << 14) | (1ULL << 15))        /* truncate, ioctl on devices */
#define READ (LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR)

// ruleset is the kernel's handle for the fence being built; fs_all is every file right this kernel knows.
static int ruleset = -1;
static unsigned long long fs_all;          /* every file right this kernel knows */

/* Let the room use PATH with ACCESS (READ, or fs_all to write too). Missing paths are skipped. */
// allow(): add one hole in the fence: PATH and everything under it gets ACCESS.
// Order: skip missing paths; limit ACCESS to what the kernel knows (and to FILE_ONLY for a single file);
// with -n only print the line; otherwise open the path and hand the rule to the kernel.
static void allow(const char *path, unsigned long long access, const char *why)
{
    struct landlock_path_beneath_attr rule = { 0 };
    struct stat st;

    if (dry_run) {                                     /* a dry run shows the rule even if the folder isn't made yet */
        printf("  %-6s %s%s%s\n", access == READ ? "read" : "write", path, why ? "   " : "", why ? why : "");
        return;
    }
    if (stat(path, &st) != 0)
        return;
    rule.allowed_access = access & fs_all & (S_ISDIR(st.st_mode) ? ~0ULL : FILE_ONLY);
    if ((rule.parent_fd = open(path, O_PATH | O_CLOEXEC)) < 0)
        return;
    syscall(SYS_landlock_add_rule, ruleset, LANDLOCK_RULE_PATH_BENEATH, &rule, 0);
    close(rule.parent_fd);
}

/* The kernel's notes about this room's refusals (audit records in /dev/kmsg), into the refusal log.
   Two passes: first find this room's number (the record naming its pid), then copy its refusals,
   which the kernel may write before that record. */
// kmsg_pass(): read the kernel's message log (/dev/kmsg) from the start, record by record.
// Pass 1 (domain still empty): find the audit record (type 1424) naming our program's pid, and take
// its "domain" number (the kernel's ID for this fence).
// Pass 2: every refusal record (type 1423) with that exact domain number is appended to the refusal log.
// O_NONBLOCK makes the reading stop when it reaches the end instead of waiting for new messages.
// EPIPE means some old messages were lost; then it just keeps reading.
// Reading /dev/kmsg may need root; if it can't open it, nothing is logged.
static int kmsg_pass(const char *want, char *domain, int size, const char *name, const char *when, FILE **out)
{
    char rec[8192], *p;
    ssize_t len;
    int fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK), n = 0;

    if (fd < 0)
        return 0;
    while ((len = read(fd, rec, sizeof rec - 1)) > 0 || (len < 0 && errno == EPIPE)) {
        if (len <= 0) continue;
        rec[len] = '\0';
        if (!domain[0]) {                                /* pass 1: this room's number */
            if (strstr(rec, "type=1424") && strstr(rec, want) && (p = strstr(rec, "domain=")))
                sscanf(p + 7, "%63s", domain);
        } else if (strstr(rec, "type=1423") && (p = strstr(rec, "domain=")) &&
                   !strncmp(p + 7, domain, strlen(domain)) && p[7 + strlen(domain)] == ' ' &&
                   (p = strstr(rec, "blockers="))) {    /* pass 2: its refusals */
            if (!*out && !(*out = fopen(rooms_log(), "a")))
                break;
            p[strcspn(p, "\n")] = '\0';
            fprintf(*out, "%s %s refused: %s\n", when, name, p + 9);
            n++;
        }
    }
    close(fd);
    (void)size;
    return n;
}

// log_refusals(): wait 0.4 s (the kernel writes its notes a moment late), run pass 1; if no domain
// was found nothing was refused, so stop; otherwise pass 2 writes them and a note says how many.
static void log_refusals(const char *name, pid_t pid)
{
    char domain[64] = "", want[96], when[32];
    time_t now = time(NULL);
    FILE *out = NULL;
    int n;

    usleep(400000);                                   /* the kernel writes its notes a moment later */
    snprintf(want, sizeof want, " pid=%d ", (int)pid);
    strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime(&now));
    kmsg_pass(want, domain, sizeof domain, name, when, &out);
    if (!domain[0])
        return;                                       /* nothing refused */
    n = kmsg_pass(want, domain, sizeof domain, name, when, &out);
    if (out) fclose(out);
    if (n) warn("%s was refused %d time(s): see %s", name, n, rooms_log());
}

// cmd_run(): order of work:
// 1. find the program: a bare name means "the piece that has bin/NAME" (first match), else /bin/NAME.
// 2. it must be one of our pieces; anything else has no room and is not run.
// 3. read its note and rooms.conf, and work out its room.
// 4. room = no (admin pieces): run it directly, no fence.
// 5. ask the kernel which Landlock version it has; none means no fence is possible, so refuse to run.
// 6. build the ruleset: which rights are fenced; if network is off (and the kernel can), TCP is fenced too.
// 7. allow the holes: its own piece and the pieces it needs (read), its data folder (write),
// /shared and USB only if its room says so, and the basics every program needs (/proc, /sys, /dev/null ...).
// 8. start it in a child: HOME and TMPDIR point at its data folder, "no new privileges" is set
// (so it can't gain rights through setuid programs), the fence is locked on, then it becomes the program.
// 9. wait, then copy any refusals to the log, and pass on the program's exit number.
int cmd_run(int argc, char **argv)
{
    char bin[PATH], data[PATH], tmp[PATH], path[PATH], copy[LINE];
    struct place p;
    struct note n;
    struct room r;
    pid_t pid;
    int status, abi;

    if (argc < 2)
        return fail("which program? (mask run PROGRAM [ARGS])");
    snprintf(bin, sizeof bin, "%s", argv[1]);
    if (!strchr(argv[1], '/')) {                       /* a name: the piece that has bin/NAME */
        glob_t g;
        snprintf(path, sizeof path, "%s/*/bin/%s", S.pieces, argv[1]);
        // glob() finds files matching a pattern with '*'; the first match is used.
        if (glob(path, 0, NULL, &g) == 0 && g.gl_pathc)
            snprintf(bin, sizeof bin, "%s", g.gl_pathv[0]);
        else
            snprintf(bin, sizeof bin, "/bin/%s", argv[1]);
        globfree(&g);
    }
    if (place_find(bin, &p) || !p.ours)
        return fail("%s isn't a program from our pieces, so it has no room", argv[1]);
    note_read("", strrchr(p.item, '/') + 1, &n);
    rooms_load("");
    room_of(p.name, &r);
    // No room: execv replaces mask with the program, exactly as if it was started directly.
    if (!r.room) {                                     /* admin: runs outside the rooms */
        if (dry_run) return printf("%s is %s: no room\n", p.name, r.type), 0;
        execv(p.host, argv + 1);
        return fail("could not start %s", p.host);
    }
    abi = (int)syscall(SYS_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
    if (abi < 1 && !dry_run)
        return fail("this kernel has no Landlock, so rooms can't be built: not run");
    // Build the list of file rights this kernel knows: ABI 1 knows 13 (bits 0-12), each later ABI adds one.
    fs_all = (1ULL << 13) - 1;                         /* ABI 1 */
    if (abi >= 2) fs_all |= 1ULL << 13;                /* refer */
    if (abi >= 3) fs_all |= 1ULL << 14;                /* truncate */
    if (abi >= 5) fs_all |= 1ULL << 15;                /* ioctl on devices */
    if (!dry_run) {
        struct room_ruleset attr = { .handled_access_fs = fs_all };
        if (abi >= 4 && !r.network)                    /* network off: no TCP at all */
            attr.handled_access_net = NET_BIND_TCP | NET_CONNECT_TCP;
        else if (!r.network)                           /* this kernel can't fence the network: say so */
            fprintf(stderr, "mask: this kernel can't keep %s off the network (needs Landlock 4, Linux 6.7+)\n", p.name);
        // The size passed tells the kernel which version of the ruleset record we're giving it
        // (8 bytes: files only; 16: plus network; 24: plus "scoped").
        ruleset = (int)syscall(SYS_landlock_create_ruleset, &attr, abi >= 6 ? sizeof attr : abi >= 4 ? 16 : 8, 0);
        if (ruleset < 0)
            return fail("could not build the room for %s", p.name);
    } else {
        printf("%s's room (%s): network %s, usb %s, shared %s\n", p.name, r.type,
               r.network ? "on" : "off", r.usb ? "on" : "off", r.shared ? "yes" : "no");
    }

    snprintf(data, sizeof data, "%s/%s", S.data, p.name);
    snprintf(tmp, sizeof tmp, "%s/tmp", data);
    // Make the data folder and its private tmp folder (if they already exist this does nothing).
    if (!dry_run) mkdir(data, 0755), mkdir(tmp, 0700);   /* a dry run (-n) changes nothing */
    allow(p.item, READ, "(its own piece)");
    snprintf(copy, sizeof copy, "%s", n.needs);
    for (char *w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
        snprintf(path, sizeof path, "%s/%s", S.pieces, w);
        allow(path, READ, "(it needs this)");
    }
    allow(data, fs_all | READ, "(its data folder)");
    if (r.shared) allow(S.shared, fs_all | READ, "(the shared folder)");
    if (r.usb) allow("/dev/bus/usb", fs_all | READ, "(usb)");
    allow("/run/resolv.conf", READ, NULL);
    allow("/proc", READ, NULL);
    allow("/sys", READ, NULL);                         /* the device list (Wi-Fi needs it) */
    allow("/dev/rfkill", fs_all | READ, NULL);
    const char *dev[] = { "/dev/null", "/dev/zero", "/dev/urandom", "/dev/random", "/dev/tty", "/dev/pts" };
    // /dev/zero, /dev/urandom, /dev/random (numbers 1 to 3) are read-only; /dev/null, /dev/tty and /dev/pts
    // can also be written to (programs write to them).
    for (size_t i = 0; i < sizeof dev / sizeof dev[0]; i++)
        allow(dev[i], i < 4 && i > 0 ? READ : fs_all | READ, NULL);
    if (dry_run)
        return 0;

    // Empty mask's print buffers first, so the child doesn't print mask's leftover text a second time.
    fflush(NULL);
    if ((pid = fork()) == 0) {
        setenv("HOME", data, 1), setenv("TMPDIR", tmp, 1);
        if (chdir(data) != 0 || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0)
            _exit(126);
        if (syscall(SYS_landlock_restrict_self, ruleset, abi >= 7 ? LANDLOCK_RESTRICT_SELF_LOG_NEW_EXEC_ON : 0) != 0)
            _exit(126);
        execv(p.host, argv + 1);
        _exit(127);
    }
    close(ruleset);
    if (pid < 0 || waitpid(pid, &status, 0) < 0)
        return fail("could not start %s", p.name);
    log_refusals(p.name, pid);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
