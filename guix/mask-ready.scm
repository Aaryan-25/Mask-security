;; mask-ready.scm: what a Guix system needs so Mask's saves and rooms work.
;; Copy the marked parts into your own /etc/config.scm, then:
;;   sudo guix system reconfigure /etc/config.scm
;; Do this before making saves: a save keeps the system it was made from.

(use-modules (gnu) (gnu packages))

(operating-system
  ;; ... your own host-name, users, bootloader, services ...

  ;; [1] Rooms boot a save over 9p, so the initrd needs these modules.
  (initrd-modules (append '("9p" "9pnet" "9pnet_virtio" "virtio_pci")
                          %base-initrd-modules))

  ;; [2] Root on btrfs, with no "subvol=" option, so Mask can choose which save boots.
  ;;     Every other disk line needs (mount-may-fail? #t): a room has no real disks,
  ;;     and a line that can't fail would stop the room while it starts.
  (file-systems (append
                 (list (file-system
                         (mount-point "/")
                         (device (uuid "PUT-YOUR-ROOT-UUID-HERE"))   ; from: sudo blkid
                         (type "btrfs"))
                       (file-system
                         (mount-point "/boot/efi")
                         (device (uuid "PUT-YOUR-EFI-UUID-HERE" 'fat))
                         (type "vfat")
                         (mount-may-fail? #t)))
                 %base-file-systems))

  ;; [3] The tools Mask runs.
  (packages (append (map specification->package '("btrfs-progs" "qemu"))
                    %base-packages)))
