#!/bin/sh
# dry.sh: tries every command in -n mode (shows what would run, changes nothing).
# Uses a pretend saves folder in /tmp, so it's safe on any computer.
# HOW THIS FILE FITS IN: "make test" runs this. It builds pretend saves and pretend systems in a temporary
# folder and checks each mask command's output. With -n, commands that would change a disk only print.
# Some later parts (mask run, mask get, mask hardware) really run, but only on files inside the temp folder.
# The order matters: later sections reuse folders and files made by earlier ones.
set -u
cd "$(dirname "$0")/.."
# T is the temporary folder; "trap ... EXIT" removes it when the test ends, pass or fail.
# The pretend mask.conf points the saves folder into T, and MASK_CONF tells mask to read it.
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir "$T/saves" "$T/saves/homework" "$T/saves/mainframe" "$T/share"
printf 'saves = %s/saves\nmemory = 1024\n' "$T" > "$T/mask.conf"
printf 'made = 2026-12-19 18:00\nload = room\nnetwork = off\nfolders = %s/share\n' "$T" > "$T/saves/homework.conf"
export MASK_CONF="$T/mask.conf"

passed=0; failed=0
# expect WHAT COMMAND...: the command's output must contain WHAT.
# expect(): run the command, keep everything it printed (errors too: 2>&1), and look for WANT in it
# (grep -F = plain text, not a pattern). Found: count a pass. Not found: count a fail and show both.
expect() {
    want=$1; shift
    out=$("$@" 2>&1)
    if printf '%s' "$out" | grep -qF -- "$want"; then passed=$((passed + 1))
    else failed=$((failed + 1)); printf 'FAILED: %s\n  wanted: %s\n  got: %s\n' "$*" "$want" "$out"; fi
}

# ---- Saves: setup, save, list, info, set, delete, load, room (all with -n). ----
expect "btrfs quota enable"                      ./mask -n setup
expect "btrfs subvolume snapshot / $T/saves/test" ./mask -n save test
expect "btrfs qgroup limit 20G"                  ./mask -n save test --size 20G
expect "snapshot $T/saves/homework $T/saves/copy" ./mask -n save copy --from homework
expect "quick-"                                  ./mask -n save
expect "already exists"                          ./mask -n save homework
expect "can't be a save's name"                  ./mask -n save "../etc"
expect "isn't allowed"                           ./mask -n save x --size lots
expect "homework"                                ./mask list
expect "action|homework|room"                    ./mask list --rows
expect "network = off"                           ./mask info homework
expect "network = on"                            ./mask -n set homework network on
expect "isn't allowed"                           ./mask -n set homework network maybe
expect "never deleted"                           ./mask -n -y delete mainframe
expect "btrfs subvolume delete $T/saves/homework" ./mask -n -y delete homework
expect "no save called"                          ./mask -n load nothing
expect "set-default $T/saves/mainframe"          ./mask -n load mainframe
expect "mount_tag=share0"                        ./mask -n load homework
expect "its copy is deleted"                     ./mask -n room homework
expect "user,model=virtio-net-pci"               sh -c "printf 'network = on\n' > '$T/saves/mainframe.conf'; ./mask -n room mainframe --keep"
# A pretend Guix save: its kernel sits behind links into the save's own /gnu/store.
# ---- A pretend Guix save, to check that links are followed INSIDE the save (inside.c, room.c). ----
G="$T/saves/guixsave"
mkdir -p "$G/var/guix/profiles" "$G/gnu/store/abc-system" "$G/gnu/store/xyz-linux/" "$G/gnu/store/def-initrd"
touch "$G/gnu/store/xyz-linux/bzImage" "$G/gnu/store/def-initrd/initrd.cpio.gz"
ln -s system-3-link "$G/var/guix/profiles/system"                  # relative, like Guix does
ln -s /gnu/store/abc-system "$G/var/guix/profiles/system-3-link"   # absolute: must stay inside the save
ln -s /gnu/store/xyz-linux "$G/gnu/store/abc-system/kernel"
ln -s /gnu/store/def-initrd/initrd.cpio.gz "$G/gnu/store/abc-system/initrd"
expect "-kernel $G/gnu/store/xyz-linux/bzImage"  ./mask -n room guixsave --keep
expect "gnu.system=/gnu/store/abc-system gnu.load=/gnu/store/abc-system/boot" ./mask -n room guixsave --keep
expect "-nographic"                              sh -c "printf 'display = none\nappend = golem.room\n' >> '$T/mask.conf'; ./mask -n room guixsave --keep"
expect "golem.room"                              ./mask -n room guixsave --keep
# The map: a Guix program in a save, found through a link into the save's own store.
# ---- mask where: H is a pretend 32-letter Guix hash. ----
H=0123456789abcdfghijklmnpqrsvwxyz
mkdir -p "$G/gnu/store/$H-grep-3.11/bin" "$G/usr/bin"
printf '\177ELF pretend program' > "$G/gnu/store/$H-grep-3.11/bin/grep"
ln -s "/gnu/store/$H-grep-3.11/bin/grep" "$G/usr/bin/grep"
expect "program: grep"                                     ./mask where "$G/usr/bin/grep"
expect "version: 3.11"                                     ./mask where "$G/usr/bin/grep"
expect "really: /gnu/store/$H-grep-3.11/bin/grep"          ./mask where "$G/usr/bin/grep"
expect "save: guixsave"                                    ./mask where "$G/usr/bin/grep"
expect "recipe: guix edit grep"                            ./mask where "$G/usr/bin/grep"
printf 'hello\n' > "$T/notes.txt"
expect "readable: yes"                                     ./mask where "$T/notes.txt"
expect "closed / unknown origin"                           ./mask where /bin/sh
expect "nothing at"                                        ./mask where "$T/nope"

# mask source: a pretend guix that answers with a packed source; mask unpacks it once.
# ---- mask source: a pretend "guix" program (in T/bin, put first on PATH) answers with a packed source. ----
mkdir -p "$T/bin" "$T/src/grep-3.11"
printf 'int main(void) { return 0; }\n' > "$T/src/grep-3.11/grep.c"
tar -czf "$T/grep-3.11.tar.gz" -C "$T/src" grep-3.11
printf '#!/bin/sh\n[ "$3" = "grep@3.11" ] && echo "%s/grep-3.11.tar.gz"\n' "$T" > "$T/bin/guix"
chmod +x "$T/bin/guix"
expect "$T/.cache/mask/source/grep-3.11"                   env PATH="$T/bin:$PATH" HOME="$T" ./mask source "$G/usr/bin/grep"
expect "grep.c"                                            ls "$T/.cache/mask/source/grep-3.11/grep-3.11"
expect "isn't from a Guix program"                         ./mask source "$T/notes.txt"
# mask map: every program in a save, biggest first; closed firmware; lines once the source was fetched.
F=abcdfghijklmnpqrsvwxyz0123456789
mkdir -p "$G/gnu/store/$F-linux-firmware-20241210/lib"
head -c 300000 /dev/zero > "$G/gnu/store/$F-linux-firmware-20241210/lib/blob"
expect "grep                         3.11           1"   env HOME="$T" ./mask map guixsave
expect "linux-firmware               20241210       closed" env HOME="$T" ./mask map guixsave
expect "(made by Guix)"                                    env HOME="$T" ./mask map guixsave
expect "2 programs"                                        env HOME="$T" ./mask map guixsave
expect "lines of code: 1"                                  sh -c "rm -rf '$T/.cache/mask'; PATH='$T/bin:$PATH' HOME='$T' ./mask source '$G/usr/bin/grep'"

# mask pieces: every piece of the OS from a pieces list, with what's installed for it.
printf '# test\n## The base\nF10 | Basic commands | coreutils + bash | BusyBox | F9 | guix: grep,coreutils\nF14 | Extra memory | (missing) | zram | F2\n' > "$T/pieces.txt"
expect "== The base"                                       env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "now:   grep 3.11"                                  env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "coreutils (not on this system)"                    env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "now:   (missing)"                                  env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "no list of pieces"                                 env MASK_PIECES="$T/none" ./mask pieces guixsave

# Our own map (no Guix): each piece in /pieces/NAME-VERSION/ with a note; /bin links point into it.
# ---- Our own map: a save with /pieces folders and notes, no Guix. ----
O="$T/saves/ours"
mkdir -p "$O/bin" "$O/pieces/busybox-1.37.0/bin" "$O/pieces/curl-8.17.0/bin" "$T/src/curl-8.17.0"
printf 'int main(void) { return 0; }\n' > "$T/src/curl-8.17.0/curl.c"
tar -cf "$T/curl.tar" -C "$T/src" curl-8.17.0
SUM=$(sha256sum "$T/curl.tar" | cut -d' ' -f1)
printf '\177ELFbusybox' > "$O/pieces/busybox-1.37.0/bin/busybox"
printf '\177ELFcurl' > "$O/pieces/curl-8.17.0/bin/curl"
ln -s /pieces/curl-8.17.0/bin/curl "$O/bin/curl"
printf 'name: busybox\nversion: 1.37.0\nwhat: commands and shell\nsource: https://busybox.net/downloads/busybox-1.37.0.tar.bz2\nfingerprint: sha256 33\nbuilt-with: musl-1.2.5\nneeds: \n' > "$O/pieces/busybox-1.37.0/piece"
printf 'name: curl\nversion: 8.17.0\nwhat: downloads\nsource: file://%s/curl.tar\nfingerprint: sha256 %s\nbuilt-with: musl-1.2.5\nneeds: busybox-1.37.0 certificates-2025\n' "$T" "$SUM" > "$O/pieces/curl-8.17.0/piece"
expect "piece: curl-8.17.0"                  ./mask where "$O/bin/curl"
expect "from: our pieces"                    ./mask where "$O/bin/curl"
expect "really: /pieces/curl-8.17.0/bin/curl" ./mask where "$O/bin/curl"
expect "needs: busybox-1.37.0 certificates-2025" ./mask where "$O/bin/curl"
expect "built with: musl-1.2.5"              ./mask where "$O/bin/curl"
expect "what breaks: mask breaks curl"       ./mask where "$O/bin/curl"
expect "from: outside guix"                  ./mask where "$O/bin"
expect "2 pieces"                            ./mask map ours
expect "certificates-2025 (MISSING)"         ./mask map ours
expect "1 link(s) point to a piece that isn't here" ./mask map ours
mkdir -p "$O/pieces/certificates-2025"
expect "note: missing"                       sh -c "mkdir -p '$O/pieces/certificates-2025/etc'; touch '$O/pieces/certificates-2025/etc/ca.crt'; ./mask where '$O/pieces/certificates-2025/etc/ca.crt'"
expect "Every link points to a piece that's here" ./mask map ours
expect "curl-8.17.0                  needs it while running" ./mask breaks busybox ours
expect "curl-8.17.0                  was built with it"      ./mask breaks musl ours
expect "nothing else uses it"                ./mask breaks curl ours
expect "$T/.cache/mask/source/curl-8.17.0"   env HOME="$T" ./mask source "$O/bin/curl"
expect "curl.c"                              ls "$T/.cache/mask/source/curl-8.17.0/curl-8.17.0"
expect "lines of code: 1"                    sh -c "rm -rf '$T/.cache/mask'; HOME='$T' ./mask source '$O/bin/curl'"
expect "doesn't match curl-8.17.0's fingerprint" sh -c "rm -rf '$T/.cache/mask'; echo extra >> '$T/curl.tar'; HOME='$T' ./mask source '$O/bin/curl'"
expect "no pieces on the map"                ./mask breaks curl homework

# Mantle of Lies step 1: rooms.conf (types, exceptions, unknown), data and shared folders, mask strays.
mkdir -p "$O/pieces/mask-1/etc/mask" "$O/etc/mask" "$O/data/curl" "$O/data/ghost" "$O/shared/documents" "$O/shared/other" "$O/run" "$O/tmp"
printf 'name: mask\nversion: 1\nwhat: the map\nneeds: busybox-1.37.0\n' > "$O/pieces/mask-1/piece"
printf '[shared]\nfolders = documents downloads\n[running]\nplaces = /run /tmp\n[type program] room = yes network = no\n[type admin] room = no\n[type data] room = no readonly = yes\n[piece curl] type = program network = yes\n[piece mask] type = admin\n[piece certificates] type = data\n' > "$O/pieces/mask-1/etc/mask/rooms.conf"
ln -s /pieces/mask-1/etc/mask/rooms.conf "$O/etc/mask/rooms.conf"
expect "== program"                          ./mask map ours
expect "== admin"                            ./mask map ours
expect "room:       program: network on"      ./mask map ours
expect "== unknown (not in rooms.conf: locked down)" ./mask map ours
expect "curl                         8.17.0" sh -c "./mask map ours | sed -n '/== program/,/==/p'"
expect "busybox"                             sh -c "./mask map ours | sed -n '/== unknown/,/How they/p'"
echo kept > "$O/data/curl/settings"; echo kept > "$O/shared/documents/notes.txt"; echo kept > "$O/run/x"; echo kept > "$O/tmp/y"
expect "No strays"                           ./mask strays ours
echo stray > "$O/data/ghost/file"; echo stray > "$O/shared/other/file"; echo stray > "$O/etc/sneaky"; ln -s /etc/elsewhere "$O/bin/odd"
expect "/data/ghost/file"                    ./mask strays ours
expect "/shared/other/file"                  ./mask strays ours
expect "/etc/sneaky"                         ./mask strays ours
expect "/bin/odd"                            ./mask strays ours
expect "4 file(s) off the map"               ./mask strays ours
expect "no pieces on the map"                ./mask strays homework

# Mantle of Lies step 2: mask run, a program in its room (the kernel's Landlock fence).
# ---- mask run: a tiny C program "try" opens a file (to write, if a 3rd word is given) and says ok or refused.
# These tests really build Landlock fences, so they need gcc and a kernel with Landlock.
R="$T/roomtest"
mkdir -p "$R/pieces/tryit-1/bin" "$R/pieces/helper-1" "$R/bin" "$R/data" "$R/shared/documents" "$R/etc"
printf '#include <stdio.h>\nint main(int c, char **v) { FILE *f = fopen(v[1], c > 2 ? "w" : "r"); printf("%%s %%s\\n", v[1], f ? "ok" : "refused"); return !f; }\n' > "$T/try.c"
if gcc -static -o "$R/pieces/tryit-1/bin/try" "$T/try.c" 2>/dev/null; then
    ln -s "$R/pieces/tryit-1/bin/try" "$R/bin/try"
    echo hi > "$R/pieces/helper-1/readme"; echo secret > "$R/etc/secret"
    printf 'name: tryit\nversion: 1\nwhat: a test\nneeds: helper-1\n' > "$R/pieces/tryit-1/piece"
    printf '[log]\nrefused = %s/data/refused.log\n[type program] room = yes network = no shared = no\n[piece tryit] type = program\n' "$R" > "$R/rooms.conf"
    printf 'pieces = %s/pieces\nrooms = %s/rooms.conf\ndata = %s/data\nshared = %s/shared\n' "$R" "$R" "$R" "$R" > "$R/mask.conf"
    export MASK_CONF="$R/mask.conf"
    expect "tryit's room (program): network off" ./mask -n run "$R/bin/try"
    expect "read   $R/pieces/helper-1   (it needs this)" ./mask -n run "$R/bin/try"
    expect "write  $R/data/tryit   (its data folder)" ./mask -n run "$R/bin/try"
    expect "notes ok"                        ./mask run "$R/bin/try" "$R/data/tryit/notes" w
    expect "readme ok"                       ./mask run "$R/bin/try" "$R/pieces/helper-1/readme"
    expect "secret refused"                  ./mask run "$R/bin/try" "$R/etc/secret"
    expect "sneaky refused"                  ./mask run "$R/bin/try" "$R/etc/sneaky" w
    expect "x refused"                       ./mask run "$R/bin/try" "$R/shared/documents/x" w
    printf '[piece tryit] type = program shared = yes\n' >> "$R/rooms.conf"
    expect "x ok"                            ./mask run "$R/bin/try" "$R/shared/documents/x" w
    expect "isn't a program from our pieces" ./mask run /bin/sh
    mkdir -p "$R/rooms"; ln -sf "$PWD/mask" "$R/rooms/try"
    expect "notes2 ok"                       sh -c "MASK_CONF='$R/mask.conf' '$R/rooms/try' '$R/data/tryit/notes2' w"
    expect "outside refused"                 sh -c "MASK_CONF='$R/mask.conf' '$R/rooms/try' '$R/etc/outside' w"
    expect "notes3 ok"                       ./mask run try "$R/data/tryit/notes3" w
    expect "tryit                program: network off, usb off, shared yes" ./mask rooms
    expect "show|tryit|program: network off" ./mask rooms --rows
    rm -f "$R/data/refused.log"
    expect "nothing refused yet"             ./mask refused
    echo "2026-12-20 17:00:00 tryit refused: fs.make_reg path=/etc/x" >> "$R/data/refused.log"
    expect "show|2026-12-20 17:00:00 tryit|fs.make_reg path=/etc/x" ./mask refused --rows
    export MASK_CONF="$T/mask.conf"
else
    echo "(no static C compiler here: room tests skipped)"
fi

# Simple Trick: mask get NAME, from a pretend release (file:// addresses).
# ---- mask get: a pretend release (file:// addresses), a pretend system in G4/sys with hello-1 installed.
G4="$T/g4"; mkdir -p "$G4/rel" "$G4/sys/pieces/hello-1/bin" "$G4/sys/bin" "$G4/sys/etc/mask" "$G4/build/hello-2/bin"
echo old > "$G4/sys/pieces/hello-1/bin/hello"; ln -s /pieces/hello-1/bin/hello "$G4/sys/bin/hello"
printf 'name: hello\nversion: 1\n' > "$G4/sys/pieces/hello-1/piece"
echo new > "$G4/build/hello-2/bin/hello"; printf 'name: hello\nversion: 2\n' > "$G4/build/hello-2/piece"
tar -czf "$G4/rel/hello-2.tar.gz" -C "$G4/build" hello-2
(cd "$G4/rel" && sha256sum hello-2.tar.gz) > "$G4/rel/pieces.sums"
printf '[{"tag_name":"scratch-9","assets":[{"browser_download_url":"file://%s/rel/pieces.sums"}]}]\n' "$G4" > "$G4/list.json"
printf 'hello 2 hello-2 github https://example.org/hello\n' > "$G4/sys/etc/mask/pieces.conf"
export GOLEM_RELEASES="file://$G4/list.json" MASK_ROOT="$G4/sys" PATH="$PWD/../simple-trick:$PATH"
expect "got: hello-2"                        ./mask get hello
expect "/pieces/hello-2/bin/hello"           readlink "$G4/sys/bin/hello"
expect "new"                                 sh -c "cat '$G4/sys/pieces/hello-2/bin/hello'"
expect "No such file"                        ls "$G4/sys/pieces/hello-1"
expect "already here: hello-2"               ./mask get hello
expect "no piece called nope"                ./mask get nope
# --here: without gcc it asks for the compiler; with gcc (like GitHub's machines) it gets as far as the recipes
if command -v gcc >/dev/null; then expect "the release has no recipes" ./mask get hello --here
else expect "needs the compiler: mask get gcc" ./mask get hello --here; fi
expect "show|hello|2 (built on github)"      ./mask get --rows
echo tampered >> "$G4/rel/hello-2.tar.gz"; rm -rf "$G4/sys/pieces/hello-2"
expect "doesn't match its fingerprint"       ./mask get hello
unset GOLEM_RELEASES MASK_ROOT

# Simple Trick: mask hardware, on a pretend /sys and kernel log.
# ---- mask hardware: a pretend /sys with two PCI devices (one with a driver) and one USB webcam.
H="$T/hw"; mkdir -p "$H/sys/bus/pci/devices/0000:00:02.0" "$H/sys/bus/pci/devices/0000:01:00.0" "$H/sys/bus/usb/devices/1-1" "$H/sys/bus/pci/drivers/i915"
printf '0x030000\n' > "$H/sys/bus/pci/devices/0000:00:02.0/class"; printf '0x8086\n' > "$H/sys/bus/pci/devices/0000:00:02.0/vendor"; printf '0x5a85\n' > "$H/sys/bus/pci/devices/0000:00:02.0/device"
ln -s ../../../bus/pci/drivers/i915 "$H/sys/bus/pci/devices/0000:00:02.0/driver"
printf '0x028000\n' > "$H/sys/bus/pci/devices/0000:01:00.0/class"; printf '0x14c3\n' > "$H/sys/bus/pci/devices/0000:01:00.0/vendor"; printf '0x7961\n' > "$H/sys/bus/pci/devices/0000:01:00.0/device"
printf '0bda\n' > "$H/sys/bus/usb/devices/1-1/idVendor"; printf '58c2\n' > "$H/sys/bus/usb/devices/1-1/idProduct"; printf 'Webcam\n' > "$H/sys/bus/usb/devices/1-1/product"
printf '[ 2.1] mt7921e 0000:01:00.0: Direct firmware load for mediatek/WIFI_RAM_CODE_MT7961_1.bin failed with error -2\n' > "$H/klog"
export SYS="$H/sys" KLOG="$H/klog" MASK_HARDWARE="$H/hardware.conf"
expect "screen"                              ./mask hardware
expect "8086:5a85  i915"                     ./mask hardware
expect "14c3:7961  NONE"                     ./mask hardware
expect "Webcam"                              ./mask hardware
expect "mediatek/WIFI_RAM_CODE_MT7961_1.bin" ./mask hardware
expect "3 without a driver or firmware"      ./mask hardware
expect "pci 0000:00:02.0 screen 8086:5a85 i915" cat "$H/hardware.conf"
expect "show|network (pci 0000:01:00.0)|NONE" ./mask hardware --rows
unset SYS KLOG MASK_HARDWARE

expect "no command called"                       ./mask -n fly

# The script's exit number: 0 only if nothing failed (so GitHub's test marks it red otherwise).
echo "$passed passed, $failed failed"
[ "$failed" -eq 0 ]
