# Where it has got to

**Version 1.3 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

For whoever picks this up. Read it first, then `plans.md`.

**It works** : OS-9 starts and can be used, on the PC and at full speed on the board. `../todo.md` has what is left.

- `../validation.md` has what was tried. Nobody has listened to the sound.
- The ROMs are in `build/roms/dragonbeta` : `../roms.md`. The disks are in `disks` (git ignores it). The old directory in `waiting`, deleted on 27th December 2026 as the owner said, had the notes, the JavaScript emulator, and the sources that this was made from.
- OS-9 needs a minute to start. `-speed 0`, and `-type`, which waits for it, make a test quick.
- In the ROM, the DMA CPU only moves the disks' bytes. Elite runs its own program on it.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time, and `/aux/systems/board.md` says who has it.
- **Never commit ROMs or disks.** They go in `build/` and `disks/`, which git ignores.
