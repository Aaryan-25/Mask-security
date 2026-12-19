;; mask-ready.scm: what a Guix system needs so Mask's saves and rooms work.
;; Copy the marked parts into your own /etc/config.scm, then:
;;   sudo guix system reconfigure /etc/config.scm
;; Do this before making saves: a save keeps the system it was made from.

(use-modules (gnu) (gnu packages) (gnu system setuid))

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

  ;; [3] The tools Mask runs (curl and git for tasks and reports).
  (packages (append (map specification->package '("btrfs-progs" "qemu" "curl" "opendoas"))
                    %base-packages))

  ;; [4] OpenDoas for root commands: small and readable, instead of sudo.
  ;;     doas must be setuid to work; its rules are in /etc/doas.conf below.
  (setuid-programs
   (cons (setuid-program (program (file-append (specification->package "opendoas") "/bin/doas")))
         %setuid-programs))

  ;; [5] doas's rules: anyone in the wheel group may use doas (asked for their password, remembered
  ;;     for a while). Only quick save, quick load and listing go without a password, so Lantern's keys
  ;;     and Needle's map work, while a program running as you can't delete or change saves unasked.
  ;;     The full path matters: doas only finds commands named without one in its own safe path.
  ;;     Put this in your own services list.
  (services (cons (extra-special-file "/etc/doas.conf"
                    (plain-file "doas.conf"
                                (string-append
                                 "permit persist :wheel\n"
                                 "permit nopass :wheel as root cmd /usr/local/bin/mask args -y save\n"
                                 "permit nopass :wheel as root cmd /usr/local/bin/mask args load --quick\n"
                                 "permit nopass :wheel as root cmd /usr/local/bin/mask args list\n"
                                 "permit nopass :wheel as root cmd /usr/local/bin/mask args list --rows\n")))
                  %base-services)))
