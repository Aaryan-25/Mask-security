# Start here: a laptop with Guix, Mask, Lantern and Needle

From a laptop with something else on it (Windows, CachyOS) to Guix as the mainframe, with Mask's saves and map,
Lantern as the face, and Needle to read the map. **Not tried end to end yet**: each step says what's been tested.
Task 9 in golem-reports checks your laptop first; send its report to Claude before step 1.

## 0. Before you start (on the old system)

- **Back up** anything you want to keep. Step 2 erases the disk.
- **Windows (the Dell):** turn **BitLocker off**, or save its recovery key. Task 9's Windows version says if it's on.
- **In the BIOS** (F2 on the Dell, F2 or Del on the Asus):
  - **Secure Boot: off.** Guix's boot isn't signed for it.
  - **VT-x (Virtualization Technology): on**, so rooms run fast. **VT-d: on** if it's there (for later).
- A **USB stick** (4 GB or more) for the installer.

## 1. The installer (with Wi-Fi)

Guix's own installer has no closed firmware, so neither laptop's Wi-Fi works in it (the Dell's Intel AC 7265
and the Asus's MediaTek MT7921 both need firmware). Use an installer built with **nonguix**, which adds the
Linux kernel and its firmware: the System Crafters `guix-installer` image is the usual one. Write it to the
USB stick (`dd`, or Rufus on Windows), and boot from it (F12 on the Dell, Esc or F8 on the Asus).

## 2. Install Guix

In the installer, choose **manual partitioning** and make:

- an **EFI partition** (~512 MB, FAT32, mounted at `/boot/efi`)
- **everything else as one btrfs partition**, mounted at `/`, **with no subvolume** (no `subvol=`).
  Mask chooses which save boots by changing btrfs's default subvolume, so nothing may pin one.
  Keep `/home` inside it (not its own subvolume), or your home won't be in saves.

Pick no desktop environment: Lantern is the face. When the installer shows the config it made, go on;
step 3 adds to it.

## 3. Make Guix ready for Mask

Open `/etc/config.scm` and add the five parts of `planned/guix/mask-ready.scm` (in this repo):

1. the 9p modules in the initrd (rooms)
2. the root file system with no `subvol=`, and `(mount-may-fail? #t)` on every other disk line
3. btrfs-progs, qemu, curl and opendoas
4. doas as a setuid program
5. `/etc/doas.conf`: your password for everything, except quick save, quick load and listing

Then: `sudo guix system reconfigure /etc/config.scm` and restart.
*(Tested: the doas rules, rooms booting a pretend Guix save, saves on a real btrfs disk. Not yet tested on a
real Guix install.)*

## 4. Mask

```
git clone https://github.com/Aaryan-25/mask-security && cd mask-security
guix shell gcc-toolchain make -- make
guix shell gcc-toolchain make python curl -- make test   # 47 checks, changes nothing
doas make install                               # /usr/local/bin/mask
doas cp mask.conf /etc/mask.conf
doas /usr/local/bin/mask setup                  # /saves, and space limits
doas /usr/local/bin/mask save mainframe         # the save that's never deleted
doas /usr/local/bin/carapace report setup       # your GitHub token, for tasks and reports (Carapace Scavenger)
```
Add `/usr/local/bin` to your PATH (Guix doesn't by itself).

## 5. Lantern

```
git clone https://github.com/Aaryan-25/lantern-menu && cd lantern-menu
guix shell gcc-toolchain make pkg-config sdl3 mesa -- make
doas make install
lantern-machine                                 # your machines; pick this laptop's
```
Copy Mask's `planned/lantern/mask.conf` to `~/.config/shadow/lantern.d/` for the SAVES tab, F5 and F9.
*(Gap: the Dell and Asus settings files are still the Arch and Void ones; Guix versions come after the task 9
reports. The Lantern desktop (compositor) also needs wlroots, not covered here yet.)*

## 6. Needle

```
git clone https://github.com/Aaryan-25/needle-terminal && cd needle-terminal
guix shell gcc-toolchain make pkg-config sdl3 mesa -- make
make install
```
The **map** extension is on by itself: Ctrl+Alt+I on any file shows where it came from, Ctrl+Alt+G opens its
source, Ctrl+Alt+S makes a quick save.

## 7. Check it

- `mask list` shows `mainframe`.
- `mask where /run/current-system/profile/bin/ls` says it's part of coreutils, from Guix.
- `mask save test`, change a file, `mask changes test` shows it. `mask -y delete test`.
- `doas mask room mainframe`: the mainframe opens in a sealed window. Close it.
- `doas mask load mainframe`, restart: the first real test that Guix boots the save Mask picks.

Send what happened as a report (`doas carapace report`), and Claude takes it from there.
