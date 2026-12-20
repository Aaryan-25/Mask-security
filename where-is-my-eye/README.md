# mask-security

**New laptop? Start with `docs/START-HERE.md`**: from Windows or CachyOS to Guix with Mask, Lantern and Needle.

Saves for your whole system, like a game's. Make a save any time; load one later; delete it when you're done.
One save runs at a time.

- **A save** is a copy of the system (a btrfs snapshot): instant, and it uses space only for what changes after.
- **Each save** has its own space limit and its own permissions, in `/saves/NAME.conf`. That file sits *outside*
  the save, so nothing running inside a save can change its own permissions.
- **Loading** a save works one of two ways:
  - `load = direct`: it boots the next time you restart. Full speed, full graphics, full control of the computer.
  - `load = room`: a throwaway copy runs now in a sealed QEMU room, with only what its permissions allow,
    and is deleted when you close the room. This is the quarantine room, for anything you don't trust.
- **The mainframe** (`keep` in mask.conf) is the save that can never be deleted.

## Commands

```
mask save [NAME] [--from SAVE] [--size 20G]   make a save (no name: a quick save named by the time)
mask list                                     every save
mask info NAME                                its permissions, and the space it really uses
mask set NAME KEY VALUE                       change a permission:  mask set homework network on
mask load NAME                                load it, the way its 'load' says
mask room NAME [--keep]                       run it in a sealed room (--keep: run the save itself, not a copy)
mask delete NAME                              remove it (asks first)
mask setup                                    the first time: makes /saves and turns on space limits

mask where FILE                               the map: what a file is and where it came from
mask source FILE                              fetch the source of the Guix program it belongs to, ready to read
mask changes SAVE [OTHER]                     every file made, changed, moved or deleted since SAVE
mask map [SAVE]                               every program in the system, biggest first
mask strays [SAVE]                            files no piece owns (off the map)
mask breaks NAME [SAVE]                       which pieces need NAME (what breaks if it's swapped)
mask pieces [SAVE]                            every piece of the OS (golem3/pieces.txt), and what it is now

```
`mask load --quick` loads the newest quick save (F9 in Lantern).

## The map

`mask where FILE` says what a file is: a part of a Guix program (which one, which version, how to see its
recipe), text you can read, or a program with no recipe ("closed / unknown origin"). A file inside a save is
followed inside that save. `mask source FILE` asks Guix for that exact version's source and unpacks it once into
`~/.cache/mask/source/NAME-VERSION`; the last line it prints is that folder. Neither needs root.
Needle's **map** extension shows this on the right (Ctrl+Alt+I) and opens the source (Ctrl+Alt+G), and colours
its folder tree by origin: from Guix (teal), yours (purple), closed or unknown (coral).

`mask map` is the whole map in one list: every program the system needs (Guix's `gc --requisites` of the
running system; a save's whole store with `mask map SAVE`), biggest first, with its version, its lines of code
(counted when `mask source` fetches it, then kept), and closed ones marked. Pieces Guix makes that aren't
programs (profiles, settings, boot files) are added up on one line. It's the list for deciding what to cut.
`-n` before a command only shows what would run. `-v` shows each command as it runs. `-y` answers yes to
every question.

## Where did a program put its files?

A program can write anywhere. `mask changes` finds all of it: quick save, run the program, then
`mask changes quick-…` lists every file made, changed, moved or deleted since, anywhere in the system
(btrfs compares the two). Run something you don't trust in a room, and everything that changed is its doing.
Loading the save from before takes it all away again. (Folders that are their own subvolumes, like a separate
`/home`, aren't in a save, so they don't show.)

## The map without Guix: our own pieces

Each piece lives in its own folder, `/pieces/NAME-VERSION/`, and the files in `/bin` are links into it.
So any file's path says which piece owns it. Each piece folder holds a note, `piece`, written when it was built:

```
name: curl
version: 8.17.0
what: downloads
source: https://curl.se/download/curl-8.17.0.tar.xz
fingerprint: sha256 4b3d...
built-with: musl-1.2.5 openssl-3.3.2      baked inside it while building
needs: busybox-1.37.0 certificates-2025   other pieces it uses while running
```

`mask where FILE` names its piece and reads its note. `mask map` lists every piece and how they're glued together,
and marks any "needs" pointing to a piece that isn't here (MISSING). `mask breaks NAME` lists the pieces that need
NAME: what breaks if you swap it. `mask source FILE` downloads the piece's source from its note, checks the
fingerprint, and unpacks it. `mask strays` lists every file no piece owns; `mask map` groups the pieces by
type, from the room rules (`../mantle-of-lies/rooms.conf`). When there's no `/pieces` folder, Mask reads Guix as before.

## Tasks and reports

These moved to their own program, Carapace Scavenger (`carapace task`, `carapace report`,
`carapace-update`): github.com/Aaryan-25/Carapace-Scavenger. Mask is the map and the saves.

## Root, with doas

Mask runs as root (btrfs needs it), through OpenDoas: small and readable. `planned/guix/mask-ready.scm` sets it up:
you're asked for your password for everything except quick save, quick load and listing, so Lantern's keys
and Needle's map work while a program running as you can't delete or change saves unasked.

## Permissions (`/saves/NAME.conf`)

```
made    = 2026-12-19 19:00
load    = direct     # direct (boots it), or room (a sealed QEMU copy)
network = off        # on or off, in a room
usb     = off        # on or off, in a room
folders = none       # folders shared into a room, split by ':', or none
size    = 20G        # space limit like 20G, or none
```
A new save starts closed (no network, no USB, nothing shared). A save made `--from` another save copies
that save's permissions.

Permissions are walls in a **room**: a room with `network = off` has no network card at all. A save loaded
**directly** runs the real computer, so it controls the hardware itself; there, permissions are notes, not walls.

## On Guix

Mask is made for a Guix mainframe. `planned/guix/mask-ready.scm` shows the three things your Guix config needs:

1. **9p modules in the initrd**, so a room can boot a save.
2. **Root on btrfs with no `subvol=` option**, so Mask can choose which save boots; every other disk line gets
   `(mount-may-fail? #t)`, because a room has no real disks.
3. **btrfs-progs and qemu** in the system's packages.

Add them, run `sudo guix system reconfigure /etc/config.scm`, and only then make saves: a save keeps the
system it was made from. (Your laptops' Wi-Fi also needs nonguix's firmware; that's separate from Mask.)

How a room finds a Guix save's system: `/var/guix/profiles/system` inside the save is a link into the
save's own `/gnu/store`. Mask follows those links **inside the save**, never on the running system, then boots
that kernel and initrd with `gnu.system=` and `gnu.load=` pointing at the save's own system.

## Building and installing

```
guix shell gcc-toolchain make -- make        # build (on Guix)
guix shell gcc-toolchain make -- make test   # every command in -n mode
sudo sh tests/real.sh                        # saves, size limits and changes on a real btrfs test disk
sudo make install                            # mask to /usr/local/bin
sudo cp mask.conf /etc/mask.conf
sudo mask setup                              # makes /saves and turns on space limits
```
Guix doesn't put `/usr/local/bin` on the PATH; add it, or call `/usr/local/bin/mask`. Mask runs as root,
because btrfs needs it. On another Linux, `make` with any C compiler works the same; see the end of mask.conf.

## What's been tested

On a real btrfs disk with QEMU (19 Dec 2026, a test machine, not your laptops):

- **Saves:** save, quick save, `--from`, list, info, set, delete, and the mainframe refusing to be deleted.
  A 200M size limit stopped a file at exactly 200 MiB.
- **Direct loading:** `mask load` made the save btrfs's default subvolume.
- **Rooms:** a pretend Guix save, with its kernel behind links into its own `/gnu/store`, booted in QEMU. The room
  mounted the save over 9p, got `gnu.system=` on its kernel line, had no network card with `network = off`
  and one (`eth0`) with `network = on`. A throwaway room's copy was deleted and the save was left untouched.

Still to try on your laptops:

- **Whether Guix's GRUB boots the save Mask picks** after `mask load` and a restart. If not, set `direct`
  in mask.conf to your own script.
- **A real Guix save in a room**, made after the reconfigure in "On Guix" above. The test room used a small
  stand-in initrd, not Guix's own.
- Folders that are their own btrfs subvolumes (like a separate `/home`) are not inside a save; check with
  `sudo btrfs subvolume list /`.
- **USB in rooms** isn't built yet: a room never gets USB, whatever `usb` says.
- **Rooms run QEMU as root.** Breaking out of QEMU is rare and hard, but not impossible.

## In Lantern

`planned/lantern/mask.conf` adds a SAVES tab (load, quick save, new save, quarantine, delete) and the keys
F5 (quick save) and F9 (load the last quick save). Copy it into `~/.config/shadow/lantern.d/`.

## Where things are

```
src/main.c              reads the command, hands it to the file that does that job
src/mask.h              the names every file shares
src/say.c               messages, errors, yes/no questions
src/run.c               runs btrfs and qemu (never through a shell)
src/settings.c          /etc/mask.conf, and where each save lives
src/conf.c              a save's permissions file
src/setup.c             mask setup
src/saves/save.c        mask save
src/saves/list.c        mask list
src/saves/info.c        mask info
src/saves/set.c         mask set
src/saves/load.c        mask load
src/saves/delete.c      mask delete
src/room/quarantine.c   mask room, and loading a save as a room
src/room/inside.c       follows links inside a save (Guix's /gnu/store)
src/map/place.c         where a file really is, and which Guix program it belongs to
src/map/where.c         mask where
src/map/source.c        mask source
src/map/changes.c       mask changes
src/map/pieces.c        our own map: the pieces and their notes (mask breaks)
src/map/map.c           mask map
../planned/guix/mask-ready.scm     what your Guix config needs
../planned/lantern/mask.conf the SAVES tab for Lantern
tests/dry.sh            make test
```
