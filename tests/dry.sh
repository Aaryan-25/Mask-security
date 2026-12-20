#!/bin/sh
# dry.sh: tries every command in -n mode (shows what would run, changes nothing).
# Uses a pretend saves folder in /tmp, so it's safe on any computer.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir "$T/saves" "$T/saves/homework" "$T/saves/mainframe" "$T/share"
printf 'saves = %s/saves\nmemory = 1024\n' "$T" > "$T/mask.conf"
printf 'made = 2026-12-19 18:00\nload = room\nnetwork = off\nfolders = %s/share\n' "$T" > "$T/saves/homework.conf"
export MASK_CONF="$T/mask.conf"

passed=0; failed=0
# expect WHAT COMMAND...: the command's output must contain WHAT.
expect() {
    want=$1; shift
    out=$("$@" 2>&1)
    if printf '%s' "$out" | grep -qF -- "$want"; then passed=$((passed + 1))
    else failed=$((failed + 1)); printf 'FAILED: %s\n  wanted: %s\n  got: %s\n' "$*" "$want" "$out"; fi
}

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
expect "-nic none"                               ./mask -n load homework
expect "mount_tag=share0"                        ./mask -n room homework
expect "its copy is deleted"                     ./mask -n room homework
expect "user,model=virtio-net-pci"               sh -c "printf 'network = on\n' > '$T/saves/mainframe.conf'; ./mask -n room mainframe --keep"
# A pretend Guix save: its kernel sits behind links into the save's own /gnu/store.
G="$T/saves/guixsave"
mkdir -p "$G/var/guix/profiles" "$G/gnu/store/abc-system" "$G/gnu/store/xyz-linux/" "$G/gnu/store/def-initrd"
touch "$G/gnu/store/xyz-linux/bzImage" "$G/gnu/store/def-initrd/initrd.cpio.gz"
ln -s system-3-link "$G/var/guix/profiles/system"                  # relative, like Guix does
ln -s /gnu/store/abc-system "$G/var/guix/profiles/system-3-link"   # absolute: must stay inside the save
ln -s /gnu/store/xyz-linux "$G/gnu/store/abc-system/kernel"
ln -s /gnu/store/def-initrd/initrd.cpio.gz "$G/gnu/store/abc-system/initrd"
expect "-kernel $G/gnu/store/xyz-linux/bzImage"            ./mask -n room guixsave --keep
expect "-initrd $G/gnu/store/def-initrd/initrd.cpio.gz"    ./mask -n room guixsave --keep
expect "gnu.system=/gnu/store/abc-system gnu.load=/gnu/store/abc-system/boot" ./mask -n room guixsave --keep
expect "nothing at /var/guix/profiles/system"              ./mask room homework --keep
# The map: a Guix program in a save, found through a link into the save's own store.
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
expect "later: BusyBox"                                    env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "now:   (missing)"                                  env MASK_PIECES="$T/pieces.txt" ./mask pieces guixsave
expect "no list of pieces"                                 env MASK_PIECES="$T/none" ./mask pieces guixsave

# mask task and mask report, against a pretend GitHub on this computer.
mkdir -p "$T/repo/task"
printf 'secret-token\n' > "$T/token"
python3 tests/fake-github.py "$T/repo" "$T/port" secret-token &
FAKE=$!
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$T/port" ] && break; sleep 0.3; done
printf 'github = http://127.0.0.1:%s\nreports = me/golem-reports\n' "$(cat "$T/port")" >> "$T/mask.conf"
export MASK_TOKEN="$T/token" MASK_RUN="$T/run"
printf 'echo hello from the task\n' > "$T/repo/task/next.sh"
expect "echo hello from the task"                          ./mask task show
expect "Not run."                                          sh -c "printf 'n\n' | ./mask task"
expect "hello from the task"                               sh -c "printf 'y\n' | ./mask task"
expect "hello from the task"                               sh -c "cat '$T'/repo/reports/*.txt"
expect "exit code: 0"                                      sh -c "cat '$T'/repo/reports/*.txt"
expect "== Saves"                                          sh -c "cat '$T'/repo/reports/*.txt"
expect "changed since you read it"                         sh -c "./mask task show >/dev/null; echo 'echo sneaky' >> '$T/run/task.sh'; ./mask task yes"
expect "sent: reports/"                                    ./mask report
expect "GitHub said 401"                                   sh -c "printf 'wrong\n' > '$T/token2'; MASK_TOKEN='$T/token2' ./mask report"
expect "no GitHub token"                                   env MASK_TOKEN="$T/none" ./mask task
kill $FAKE
unset MASK_TOKEN MASK_RUN

expect "no command called"                       ./mask -n fly

echo "$passed passed, $failed failed"
[ "$failed" -eq 0 ]
