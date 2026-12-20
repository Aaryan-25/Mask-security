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

## Built (step 2): the rooms
`mask run PROGRAM [ARGS]` starts a program in its room, held by the kernel's own fence (Landlock):
it can read and run its own piece and the pieces its note says it needs; it can write only in `/data/NAME`
(and `/shared` if allowed); TCP network only with `network = yes`; USB only with `usb = yes`.
Everything else is refused by the kernel. After the program ends, the kernel's notes about what it refused
are written to the refusal log (`/data/mask/refused.log`). This needs a kernel with Landlock and audit
(`audit=1` at start-up). Admin pieces run as they are. `mask -n run PROGRAM` shows the room without running it.

## Built (step 3)
`mask map` shows each piece's room; `mask rooms` and `mask refused` (with `--rows` for Lantern);
Lantern's ROOMS tab (in `planned/lantern/mask.conf`): rooms, refusals, and a button to open the rules.
