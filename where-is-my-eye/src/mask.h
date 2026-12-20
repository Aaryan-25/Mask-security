/* mask.h: the names every file of Mask shares.
   Mask keeps saves, like a game: a save is a copy of the system (a btrfs snapshot),
   with its own space limit and its own permissions. One save runs at a time. */
// HOW THIS FILE FITS IN: this is the "table of contents" every .c file includes.
// It lists the shared names (functions, settings, record shapes) so one file can call another.
// Nothing here does work by itself; the real code lives in the .c file named in each section below.
// The #ifndef / #define / #endif lines stop the file from being read twice if two files include it.
#ifndef MASK_H
#define MASK_H

// PATH and LINE are the standard box sizes for text: PATH for file paths, LINE for one line of text.
// Changing them changes the size of every box at once; making them smaller can cut long paths short.
#define PATH 4096
#define LINE 1024

/* ---- say.c: talking to the person ---- */
void say(const char *fmt, ...);   /* a normal message                    */
void warn(const char *fmt, ...);  /* something to know; work goes on     */
int  fail(const char *fmt, ...);  /* something went wrong; returns 1     */
int  ask(const char *fmt, ...);   /* yes or no; returns 1 for yes        */
extern int yes_to_all;            /* -y: answer yes without asking       */

/* ---- run.c: running other programs (btrfs, qemu) ---- */
extern int dry_run;               /* -n: only show what would run        */
extern int verbose;               /* -v: also show each command it runs  */
int run(const char *prog, ...);   /* run(prog, arg, ..., NULL); 0 = worked */
int run_argv(char *const argv[]);
int run_capture(char *const argv[], char *out, int size);   /* run, keep what it prints */
int run_lines(char *const argv[], void (*each)(const char *line, void *data), void *data);

/* ---- settings.c: Mask's own settings (/etc/mask.conf) and save paths ---- */
// "struct settings" is one record holding every setting from /etc/mask.conf.
// There is exactly one of these, called S, filled in by settings_load() when mask starts.
// Every command then reads S.saves, S.pieces etc. instead of reading the file again.
struct settings {
    char saves[PATH];    /* where saves live                              */
    char pieces[PATH];   /* where the pieces live, one folder each (/pieces) */
    char rooms[PATH];    /* Mantle of Lies: the rules (/etc/mask/rooms.conf) */
    char data[PATH];     /* each piece's own folder to write in (/data/NAME) */
    char shared[PATH];   /* the one shared folder (/shared)               */
    char from[PATH];     /* what a new save copies when no --from is given */
    char keep[LINE];     /* the save that's never deleted (the mainframe) */
    char direct[LINE];   /* the command that makes a save boot next       */
    char system[PATH];   /* Guix: the save's system link, or empty        */
    char kernel[PATH];   /* a save's kernel, for rooms (inside the save)  */
    char initrd[PATH];   /* a save's initrd, for rooms                    */
    char memory[32];     /* a room's memory, in MB                        */
    char display[32];    /* how a room's screen is shown (none: this terminal) */
    char append[LINE];   /* extra words for a room's kernel command line  */
};
extern struct settings S;
int  settings_load(void);
void save_path(char *out, const char *name);   /* /saves/NAME        */
void conf_path(char *out, const char *name);   /* /saves/NAME.conf   */
int  exists(const char *path);
int  is_running(const char *path);             /* is this save the one running now? */
int  valid_name(const char *name);
int  save_find(const char *name, char *path, const char *use);   /* a save that exists, or why not */

/* ---- conf.c: a save's permissions (/saves/NAME.conf, kept outside the save) ---- */
// "struct save_conf" is the record for ONE save's permissions file (/saves/NAME.conf).
// conf_read() fills it from the file, conf_set() changes one field (after checking it), conf_write() saves it back.
struct save_conf {
    char made[64];       /* when it was made                       */
    char load[16];       /* direct, or room (quarantine)           */
    char network[8];     /* on or off                              */
    char usb[8];         /* on or off                              */
    char folders[PATH];  /* folders shared into a room, or none    */
    char size[32];       /* space limit like 20G, or none          */
};
void conf_defaults(struct save_conf *c);
int  conf_read(const char *name, struct save_conf *c);
int  conf_write(const char *name, const struct save_conf *c);
int  conf_set(struct save_conf *c, const char *key, const char *value);

/* ---- map/place.c: where a file really is, and which Guix program it belongs to ---- */
// "struct place" is the answer to "where does this file really live, and who owns it?".
// place_find() fills it in; mask where, mask source and mask run all use it.
struct place {
    char save[LINE];     /* the save it's in, or empty for the running system   */
    char guest[PATH];    /* its real path, as its own system sees it             */
    char host[PATH];     /* its real path on this disk                           */
    char item[PATH];     /* its Guix store item (/gnu/store/HASH-NAME-VERSION), or empty */
    char name[LINE];     /* the Guix program's name, like grep                   */
    char version[LINE];  /* and its version, like 3.11                           */
    int ours;            /* 1: a piece of our own map (/pieces), not Guix          */
};
int place_find(const char *path, struct place *p);

/* ---- map/pieces.c: our own map: /pieces/NAME-VERSION/ with a note (piece) in each ---- */
// "struct note" holds one piece's note file (/pieces/NAME-VERSION/piece), one field per "key: value" line.
struct note {
    char folder[LINE], name[LINE], version[LINE], what[LINE];
    char source[LINE], fingerprint[LINE], built_with[LINE], needs[LINE];
};
int note_read(const char *root, const char *folder, struct note *n);
int pieces_each(const char *root, void (*each)(const struct note *n, void *data), void *data);
int piece_here(const char *root, const char *folder);
int store_name(const char *item, char *name, char *version);   /* HASH-grep-3.11 -> grep, 3.11 */
long long lines_known(const char *name, const char *version);  /* counted by mask source, or -1 */

/* ---- the commands, one file each ---- */
// Each mask command is one function named cmd_SOMETHING. main.c looks at the word you typed
// (save, list, where ...) and calls the matching cmd_ function. argc/argv are the words after "mask".
int cmd_setup(int argc, char **argv);    /* setup.c           */
int cmd_save(int argc, char **argv);     /* saves/save.c      */
int cmd_list(int argc, char **argv);     /* saves/list.c      */
int cmd_info(int argc, char **argv);     /* saves/info.c      */
int cmd_set(int argc, char **argv);      /* saves/set.c       */
int cmd_load(int argc, char **argv);     /* saves/load.c      */
int cmd_delete(int argc, char **argv);   /* saves/delete.c    */
int cmd_where(int argc, char **argv);    /* map/where.c       */
int cmd_source(int argc, char **argv);   /* map/source.c      */
int cmd_changes(int argc, char **argv);  /* map/changes.c     */
int cmd_map(int argc, char **argv);      /* map/map.c         */
int cmd_pieces(int argc, char **argv);   /* map/map.c         */
int cmd_breaks(int argc, char **argv);   /* map/pieces.c      */
int cmd_strays(int argc, char **argv);   /* map/strays.c      */

/* ---- ../mantle-of-lies/src/rooms.c: rooms.conf, the rules of each piece's room ---- */
// "struct room" is the rules for one piece: which type it is and its on/off switches.
// "set" remembers which switches a rooms.conf line actually named, so a piece's own line only
// overrides what it mentions and leaves the rest as its type says.
struct room {
    char type[32];       /* program, service, admin, data, driver, boot, build-only, unknown */
    int room, network, usb, shared, readonly;   /* the switches: 1 = yes */
    int set;             /* which switches a line named (inside rooms.c) */
};
int  rooms_load(const char *root);               /* ROOT + S.rooms; missing: all unknown */
void room_of(const char *piece, struct room *r);
int  rooms_types(char names[][32], int max);     /* the types, in rooms.conf's order */
const char *rooms_shared(void);                  /* the folders inside /shared */
const char *rooms_running(void);                 /* places made while running: never strays */
const char *rooms_log(void);                     /* where refusals are written */
int  cmd_rooms(int argc, char **argv);           /* ../mantle-of-lies/src/show.c */
int  cmd_refused(int argc, char **argv);
void room_words(const struct room *r, char *out, int size);
int  cmd_run(int argc, char **argv);             /* ../mantle-of-lies/src/run.c: a program in its room */
int  cmd_room(int argc, char **argv);            /* ../mantle-of-lies/src/room.c: a save as a sealed computer */
// (This line just repeats that save_conf exists; it is harmless because the full shape is above.)
struct save_conf;
int  room_run(const char *name, const struct save_conf *c, int keep);
int inside(const char *root, const char *path, char *guest);   /* map/inside.c */

#endif
