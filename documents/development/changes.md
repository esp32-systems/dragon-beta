# Changes, newest first

## 1st January 2027 : version 1.7

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.6

- **On the SD card, everything but the ROMs is in `/software/dragon-beta`**, which was `/dragon-beta`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/dragon-beta`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.5

- **On the SD card, the ROMs go in `/systems/roms/dragon-beta`**, which were in `/roms`. **Everything else is in `/dragon-beta`**, which was `/dragonbeta`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/dragon-beta`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.4

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : joysticks are numbered from 1, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, Escape runs it, F3 shows all of the memory (it was F4), and F10 is the other processor (it was F3). F6 and the Windows key do nothing now : Scroll Lock stops it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.

## 26th December 2026 : version 1.3

- **The serial port works** : OS-9's `/t1`, on the board's UEXT connector, or a TCP port on a PC (`-uart`). `tsmon /t1&` lets a second person log in.

## 26th December 2026 : version 1.2

- **The board's green LED flashes while something loads.**
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.
- **The debugger's disassembly is in lower case**, but for its hex numbers.

## 26th December 2026 : version 1.1

- **Version 1.1.**
- `.hfe` disks, which the replica board's project has. They are only read.
- Empty disks can be made from the menu, formatted for OS-9.
- The machine takes less of the board : 36% of core 0 at Elite's title.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026

- **The first version** : a Dragon Beta that starts OS-9, with both CPUs, four drives, all its pictures, a mouse and a printer, on the PC and the board.
