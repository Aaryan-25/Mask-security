# mask-security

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
```
`-n` before a command only shows what would run. `-y` answers yes to every question.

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

## Building and installing

```
make                 # needs a C compiler; nothing else
make test            # tries every command in -n mode; changes nothing
sudo make install    # mask to /usr/local/bin, mask.conf to /etc (kept if you already have one)
sudo mask setup
```
Mask needs `btrfs-progs`, and `qemu` for rooms. It runs as root, because btrfs needs it.

## Before you rely on it

- **Your system must be on btrfs**, with `/` as a subvolume. Folders that are their own subvolumes (like a
  separate `/home`) are not inside a save; check with `btrfs subvolume list /`.
- **Direct loading** uses `btrfs subvolume set-default`. That only works if your boot entry and fstab don't
  name a subvolume (`subvol=` in `rootflags` or fstab). If they do, set `direct` in mask.conf to your own script.
- **Rooms** boot the save's own kernel, with the save as their disk over 9p. On Arch, add
  `MODULES=(9p 9pnet 9pnet_virtio virtio_pci)` to `/etc/mkinitcpio.conf` and run `mkinitcpio -P` before
  making the save. The save's fstab still names your real disk; in a room those lines fail, so mark them `nofail`.
- **USB in rooms** isn't built yet: a room never gets USB, whatever `usb` says.
- **Rooms run QEMU as root.** QEMU is large; breaking out of it is rare and hard, but not impossible.

## In Lantern

`lantern/mask.conf` adds a SAVES tab (load, quick save, new save, quarantine, delete) and the keys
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
lantern/mask.conf       the SAVES tab for Lantern
tests/dry.sh            make test
```
