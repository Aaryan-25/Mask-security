# mask-security

Mask: the heart of the OS. It knows every piece, keeps the saves, and decides what each program may touch.
Three parts:

## 1. Where is my eye? (built: `where-is-my-eye/`)
The map and the saves. Every file belongs to a piece (`/pieces/NAME-VERSION/`, with a note); `mask where`,
`mask map`, `mask breaks`, `mask source`; saves (`mask save`, `load`, `list`, `changes` …).
Build: `make` (here, or in where-is-my-eye/). Test: `make test`. Details: `where-is-my-eye/README.md`.

## 2. Mantle of Lies (step 1 built: `mantle-of-lies/`)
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
| Build from source (planned): fetch each piece's code from its own home (GitHub and so on), build it with our own compiler, put it in its folder with its note. Today this is done on GitHub by `golem/scratch/make.sh`, with a borrowed compiler (the seed) | golem repo, `scratch/` (for now) |
| Diagnostics | to be defined |

## Folders here
```
where-is-my-eye/   Mask as built and used now
mantle-of-lies/    the room rules (rooms.conf) and their reader, built into mask
planned/           kept for later, not built: QEMU rooms, the Lantern page, Guix settings, the laptop check
```
