#!/bin/sh
# real.sh: saves, size limits and changes on a REAL btrfs disk (a 600 MB file, mounted for the test).
# Needs root, btrfs-progs and a kernel with btrfs. Everything is made in /tmp and removed at the end.
#   sudo sh tests/real.sh
# HOW THIS FILE FITS IN: the test that dry.sh can't do: real btrfs copies, space limits and change lists.
# It makes a 600 MB pretend disk in a file, formats it as btrfs, mounts it, runs mask on it, then removes it.
set -u
cd "$(dirname "$0")/.."
[ "$(id -u)" = 0 ] || { echo "real.sh needs root (it mounts a test disk)"; exit 1; }
T=$(mktemp -d)
IMG=$T/disk.img; MNT=$T/disk
# cleanup(): runs at the end however the test ends: leave the folder, unmount the disk, delete everything.
cleanup() { cd /; umount "$MNT" 2>/dev/null; rm -rf "$T"; }
trap cleanup EXIT
truncate -s 600M "$IMG" && mkfs.btrfs -q "$IMG" && mkdir "$MNT" && mount -o loop "$IMG" "$MNT" || { echo "couldn't make a btrfs test disk"; exit 1; }
# "root" plays the running system; mask.conf's "from" points at it, so saves copy it instead of the real "/".
btrfs -q subvolume create "$MNT/root"
mkdir -p "$MNT/root/etc"; echo hello > "$MNT/root/etc/note"; echo old > "$MNT/root/etc/old"
printf 'saves = %s/saves\nfrom = %s/root\n' "$MNT" "$MNT" > "$T/mask.conf"
export MASK_CONF="$T/mask.conf"

passed=0; failed=0
# expect(): same as in dry.sh: run, look for the wanted text, count pass or fail.
expect() {
    want=$1; shift
    out=$("$@" 2>&1)
    if printf '%s' "$out" | grep -qF -- "$want"; then passed=$((passed + 1))
    else failed=$((failed + 1)); printf 'FAILED: %s\n  wanted: %s\n  got: %s\n' "$*" "$want" "$out"; fi
}

expect "ready"                          ./mask setup
expect "saved 'before'"                 ./mask save before --size 100M
expect "saved 'mainframe'"              ./mask save mainframe
expect "before"                         ./mask list
# A save is its own copy: changing the system doesn't change it.
echo changed > "$MNT/root/etc/note"
expect "hello"                          cat "$MNT/saves/before/etc/note"
# The size limit holds.
# Writing 150 MB into a save limited to 100 MB must be stopped by btrfs.
expect "Disk quota exceeded"            dd if=/dev/zero of="$MNT/saves/before/big" bs=1M count=150
rm -f "$MNT/saves/before/big"; sync
# Changes since a save: made, changed, moved, deleted.
mkdir -p "$MNT/root/home/me/.config/prog"; echo x > "$MNT/root/home/me/.config/prog/settings"
mv "$MNT/root/etc/old" "$MNT/root/etc/new"
expect "made     /home/me/.config/prog/settings" ./mask changes before
expect "changed  /etc/note"             ./mask changes before
expect "moved    /etc/new   (was /etc/old)" ./mask changes before
rm "$MNT/root/etc/note"
expect "deleted  /etc/note"             ./mask changes before
expect "nothing changed"                ./mask changes before before
# Delete, and the mainframe that can't be.
expect "never deleted"                  ./mask -y delete mainframe
expect "deleted 'before'"               ./mask -y delete before
expect "set-default"                    ./mask -v load mainframe
expect "no quick saves yet"             ./mask load --quick
# Two quick saves a second apart; load --quick must pick the newer one, which btrfs then boots by default.
./mask save >/dev/null; sleep 1; ./mask save >/dev/null
expect "loads when you restart"         ./mask load --quick
expect "$(ls "$MNT/saves" | grep '^quick-' | grep -v conf | sort | tail -1)" btrfs subvolume get-default "$MNT"

echo "$passed passed, $failed failed (on a real btrfs disk)"
[ "$failed" -eq 0 ]
