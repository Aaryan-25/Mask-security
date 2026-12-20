# The tests for rooms, kept for when rooms are built again (they ran in where-is-my-eye/tests/dry.sh).
expect "mount_tag=share0"                        ./mask -n room homework
expect "its copy is deleted"                     ./mask -n room homework
expect "user,model=virtio-net-pci"               sh -c "printf 'network = on\n' > '$T/saves/mainframe.conf'; ./mask -n room mainframe --keep"
expect "-kernel $G/gnu/store/xyz-linux/bzImage"            ./mask -n room guixsave --keep
expect "-initrd $G/gnu/store/def-initrd/initrd.cpio.gz"    ./mask -n room guixsave --keep
expect "gnu.system=/gnu/store/abc-system gnu.load=/gnu/store/abc-system/boot" ./mask -n room guixsave --keep
expect "nothing at /var/guix/profiles/system"              ./mask room homework --keep
expect "-nic none"                               ./mask -n load homework
