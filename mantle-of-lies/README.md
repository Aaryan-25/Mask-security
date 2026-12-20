# Mantle of Lies: rooms

Every program lives in a room and can only touch what it's allowed to. All the rules are in one file,
`rooms.conf` (on the system: `/etc/mask/rooms.conf`, installed with Mask, so it's on the map too).

```
[shared]   folders = documents downloads pictures     the one shared folder, /shared, and what's in it
[running]  places = /dev /proc /sys /run /tmp /root   made while running: never strays
[log]      refused = /data/mask/refused.log           where refusals go (Lantern shows them)
[type program]  room = yes  network = no  usb = no  shared = no     a type's defaults
[piece curl]    type = program  network = yes                       a piece: only what differs
```

Types: program, service, admin (a short list, no room), data, driver, boot, build-only, and unknown.
A piece that isn't listed is **unknown**: a room with everything off, until you allow more.
Each piece writes only in its own data folder, `/data/NAME/`; a few may use `/shared/`.

## Built so far (step 1)
- `rooms.conf` and its reader (`src/rooms.c`), built into `mask`
- `mask map` groups the pieces by type
- `mask strays` lists every file no piece owns (data of a piece that isn't here, a shared folder not in the list,
  anything outside the pieces)

## Next
- step 2: the rooms themselves (`mask run`), refusals logged
- step 3: rooms on the map, and Lantern pages for the rules and the refusals
