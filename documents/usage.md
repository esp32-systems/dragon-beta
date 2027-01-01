# Using it

It is a Dragon Beta, or Dragon 128 : two 6809s, 256K and up to four disk drives. Dragon Data made a few before it closed in 1984. It runs OS-9 Level 2, from a disk. It needs two ROMs : see `roms.md`.

## On a PC

```
make -C source/beta emulator
build/beta -load os9-system.dsk
```

It needs a C compiler, CMake and SDL3. `build/beta --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-load <file>` | A disk from the PC, in drive 0 |
| `-0` to `-3` `<path>` | A disk in that drive, on the storage |
| `-memory <k>` | 128, 256 as it is without this, 512 or 768 |
| `-turbo` | The CPUs as fast as they will go |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-type <text>` | Type it when the disk has been quiet for 5 seconds. `\n` is ENTER |
| `-frames <n>` `-screenshot <file>` `-dump <file>` | Run for so long, then save the picture, or the memory |
| `-samples <file>` | Save the sound, instead of playing it |
| `-debug` | Start in the debugger |
| `-storage <dir>` `-headless` `-control [port]` | Where the "SD card" is, no window, and `control.py` |

## OS-9

It takes about a minute to start, as a real one does. "Speed" in the menu makes it quicker. Then it asks for the time : type it as `84/10/01 12:00:00`, or press Enter.

| | |
| --- | --- |
| `dir` `dir e /d1` | What is in this directory, or on drive 1, in full |
| `chd /d1` | Work on drive 1 |
| `list name` | Show a text file |
| `copy /d0/a /d1/b` | Copy a file |
| `dir cmds` | The commands there are |
| `mdir` | What is in memory |
| `basic09 #16k` | BASIC09, with 16K. `bye` leaves it |

Letters needn't be capitals. Something that isn't found is `Error #216`.

**The graphics demonstration**, on the disk of that name in drive 1. In the demonstration, press the space bar to go on :

```
load /d1/object/graphics /d1/object/chrset
chd /d1/demo
basic09 #16k
load demo.merge
run gfxdemo
```

## Keys

Letters, digits and signs are where the PC has them. The Beta has no sign for a pound, but shows `#` as one. The others :

| | |
| --- | --- |
| Backspace, Delete | DELETE |
| Home | CLEAR |
| Alt | ALT |
| The number pad, and the arrows | The number pad |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-F12 | Turbo |
| Ctrl-Escape | Restart, as if it was turned off and on |

A mouse is the Beta's mouse. The first gamepad is the number pad's 4, 6, 8, 2 and the space bar, and the second is A, D, W, S and Q.

## The debugger

| | |
| --- | --- |
| Scroll Lock | Stop, and run again |
| F5, Escape | Run |
| F7, F8 | One instruction, or over a call |
| F9 | A breakpoint at the top line, or none |
| F2 | Back to where it is |
| F3 | The memory as the processor sees it, or all of it |
| F10 | The other processor |
| F1 | Restart |
| 0-9, A-F | The code's address. With Shift, the memory's |
| Up, Down | The memory, a screenful back or on |
| Tab, held | The picture |

## Disks

| | |
| --- | --- |
| `.dmk` | Everything that is on the disk |
| `.dsk` `.os9` `.img` | Only the sectors : 10 for the first track, and 16 for each of the others |

What is written to a disk is saved soon after the last of it.

`.hfe` files can be used too, which have what a real disk's head reads. They are only read.

**To make an empty disk**, choose "(make an empty one here)" for a drive in the menu. It is formatted for OS-9, with 80 tracks and two sides : 638K.

| Bytes | In drive 1 | |
| --- | --- | --- |
| 326,144 | `format /d1` | 40 tracks, two sides |
| 653,824 | `format /dd1` | 80 tracks, two sides |

## The printer

What goes to OS-9's `/p` is added to `printer.txt`, which on the board is in `/software/dragon-beta` on the SD card. `list greeting >/p` is one way.

## The serial port

OS-9 has it as `/t1`, at 9600 baud, 8 bits and no parity.

- **On the board** it is the UEXT connector : pin 3 is TXD (sent), pin 4 RXD (received), pin 2 ground, at 3.3V. A 3.3V USB serial adapter connects it to a PC. A real RS-232 port needs a converter.
- **On a PC**, start it with `-uart`, and connect to port 6511 on the same computer with a terminal program that can use TCP, or `nc localhost 6511`.

`echo hello >/t1` sends a line. **`tsmon /t1&` lets somebody else log in there** : they press RETURN twice, and have a shell of their own while you use yours.

## The menu

It chooses the memory, disks, speeds and volume. The memory changes at the next restart. What you choose is kept in `dragonbeta.cfg`, which on the board is in `/software/dragon-beta` on the SD card.

- **RESET** keeps what is in memory, but OS-9 starts again.
- **CPUs** : "Turbo" gives both processors all the time there is. The picture, the clock and the disks stay as they were.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
