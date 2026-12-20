# before-install.sh: look at a laptop before installing Guix. Changes NOTHING: it only reads.
# Run it from the Guix installer's shell (or any Linux):  sh before-install.sh
# What it checks: which system and laptop this is, the processor's virtual-machine support (rooms need VT-x;
# VT-d for a network room later), memory, disks and their filesystems (saves need btrfs), the Wi-Fi chip and
# its firmware, the graphics, and whether doas, curl, git, qemu and btrfs are here yet.
PATH=/usr/local/bin:/usr/local/sbin:/usr/bin:/usr/sbin:/bin:/sbin
dmi() { cat "/sys/class/dmi/id/$1" 2>/dev/null; }

echo "== System"
grep -m1 PRETTY_NAME /etc/os-release 2>/dev/null | cut -d= -f2 | tr -d '"'
uname -srm
[ -f /etc/golem/version ] && echo "Golem version: $(cat /etc/golem/version)"

echo "== Laptop"
echo "$(dmi sys_vendor) $(dmi product_name)   BIOS $(dmi bios_version) ($(dmi bios_date))"
[ -d /sys/firmware/efi ] && echo "starts with: UEFI" || echo "starts with: legacy BIOS"

echo "== Processor and virtual machines (rooms)"
grep -m1 'model name' /proc/cpuinfo | cut -d: -f2-
echo "threads: $(grep -c ^processor /proc/cpuinfo)"
grep -q -w vmx /proc/cpuinfo && echo "VT-x: yes (rooms can run fast)" || echo "VT-x: NO, or turned off in the BIOS"
[ -e /dev/kvm ] && echo "/dev/kvm: there" || echo "/dev/kvm: missing (VT-x off in the BIOS, or the kvm_intel module not loaded)"
if [ -d /sys/kernel/iommu_groups ] && [ -n "$(ls /sys/kernel/iommu_groups 2>/dev/null)" ]; then
    echo "VT-d (IOMMU): on, $(ls /sys/kernel/iommu_groups | wc -l) groups"
else
    echo "VT-d (IOMMU): off or not supported (only needed for a network room, later)"
fi
dmesg 2>/dev/null | grep -i -m3 -E 'DMAR|IOMMU'

echo "== Memory"
grep -E 'MemTotal|MemAvailable|SwapTotal' /proc/meminfo

echo "== Disks and filesystems (saves need btrfs)"
lsblk -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINTS 2>/dev/null || lsblk -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINT
echo "the system (/) is on: $(findmnt -no FSTYPE / 2>/dev/null)"
if lsblk -o FSTYPE 2>/dev/null | grep -qi bitlocker; then
    echo "BITLOCKER: a Windows partition is locked. Turn BitLocker off in Windows (or save its key) before erasing anything."
fi
df -h / 2>/dev/null | tail -1
grep -qw btrfs /proc/filesystems && echo "this kernel can read btrfs: yes" || echo "this kernel can read btrfs: not loaded now"

echo "== Wi-Fi and network (which firmware Guix will need)"
for n in /sys/class/net/*; do
    [ "${n##*/}" = lo ] && continue
    w=wired; [ -d "$n/wireless" ] && w=wifi
    echo "${n##*/}: $w, driver $(basename "$(readlink "$n/device/driver" 2>/dev/null)" 2>/dev/null)"
done
for d in /sys/bus/pci/devices/*; do
    case "$(cat "$d/class")" in 0x0280*) echo "Wi-Fi chip: $(cat "$d/vendor"):$(cat "$d/device"), driver $(basename "$(readlink "$d/driver" 2>/dev/null)" 2>/dev/null)";; esac
done
dmesg 2>/dev/null | grep -i firmware | grep -i -E 'iwlwifi|mt79|mt76|loaded|fail' | tail -5

echo "== Graphics"
for c in /sys/class/drm/card?; do [ -e "$c" ] && echo "${c##*/}: $(basename "$(readlink "$c/device/driver" 2>/dev/null)" 2>/dev/null)"; done

echo "== Tools Mask needs (here now?)"
for t in doas sudo curl git qemu-system-x86_64 btrfs guix gcc make; do
    command -v "$t" >/dev/null 2>&1 && echo "$t: yes" || echo "$t: no"
done

echo
echo "Done: nothing was changed. Send this to Claude (a photo of the screen is fine)."
