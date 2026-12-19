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
expect "no command called"                       ./mask -n fly

echo "$passed passed, $failed failed"
[ "$failed" -eq 0 ]
