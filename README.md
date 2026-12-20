# mask-security

Mask: the heart of the OS. It knows every piece, keeps the saves, and decides what each program may touch.
Three parts:

## 1. Where is my eye? (built: `where-is-my-eye/`)
The map and the saves. Every file belongs to a piece (`/pieces/NAME-VERSION/`, with a note); `mask where`,
`mask map`, `mask breaks`, `mask source`; saves (`mask save`, `load`, `list`, `changes` …).
Build: `make` (here, or in where-is-my-eye/). Test: `make test`. Details: `where-is-my-eye/README.md`.

## 2. Mantle of Lies (built: `mantle-of-lies/`: rooms.conf, mask run, mask rooms, mask refused)
Rooms: every program in a room, with only what it may touch. One rules file (`rooms.conf`): types and their
defaults, each piece's exceptions, one shared folder, refusals logged and shown in Lantern.
QEMU rooms for heavy cases are kept in `planned/room/`.

## 3. Simple Trick (Mask's links to the outside, and diagnostics)
Each lives in its own place:

| What | Where |
|---|---|
| Carapace Scavenger: tasks from Claude (only after your y), reports, carapace-update | github.com/Aaryan-25/Carapace-Scavenger |
| Needle's map extension: the map panel and the coloured folder tree | github.com/Aaryan-25/needle-terminal, `extensions/map/` |
| Mask's page for Lantern: the SAVES tab and F5/F9 keys | here, `planned/lantern/mask.conf` |
| Get pieces (built: `simple-trick/mask-get`, as `mask get NAME`), two ways: **download from GitHub** (built there, the finished folder put in place) or **build on the system** (the same recipe, with our own compiler). Either way the piece gets its folder and its note, which says where it was built. Today this is done on GitHub by `golem/scratch/make.sh`, with a borrowed compiler (the seed) | golem repo, `scratch/` (for now) |
| Pieces list (built): `pieces.conf`, one line per piece: where it comes from, its version, where it's built | next to `rooms.conf` |
| Lantern page for pieces (built: PIECES tab in `planned/lantern/mask.conf`): type a piece's name to get it ("Build here" comes with the compiler piece); a list of every piece with where it's from, where it was built, its type and permissions; tap one to see its note and change its switches. A new piece starts as unknown (locked down) | Lantern, reading `pieces.conf` and `rooms.conf` |
| Hardware check (built: `simple-trick/mask-hardware`, as `mask hardware`): every device the kernel sees, its kind and ids, and the driver working it or NONE; firmware the kernel couldn't find. Table: `/data/mask/hardware.conf`, written at every start-up; Lantern's HARDWARE tab | here |
| Diagnostics | to be defined |

## Folders here
```
where-is-my-eye/   Mask as built and used now
mantle-of-lies/    the rooms: rooms.conf, mask run, mask rooms, mask refused (built into mask)
simple-trick/      mask get (mask-get): get a piece built on GitHub
planned/           kept for later, not built: QEMU rooms, the Lantern page, Guix settings, the laptop check
```
