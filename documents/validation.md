# What was tried

On the PC, 25th December 2026, unless it says otherwise. Nobody has listened to it, and no real Beta was there to compare with.

## Beside a JavaScript emulator

It is the owner's, and shares some of its ideas with this, so both could be wrong in the same way. The pictures were looked at side by side, and have the same layout and colours.

| | |
| --- | --- |
| OS-9 Level 2, version 1.2 | At its first question |
| Elite, in two sizes | At its title |

A demonstration of the Beta's pictures (text, 16 colours, colours that change on every line, and scrolling) was looked at too. It gets to each scene later here, as disks take as long as real ones.

## OS-9

| | |
| --- | --- |
| Starting | From a `.dmk`, a `.dsk`, and a `.dmk` that has lost its single density track |
| Commands | `dir`, `list`, `copy`, `cmp`, `dcheck`, `free`, `mdir`, `echo`, `display` |
| Writing | BASIC09 (23K) copied to a `.dsk` and to a `.dmk` : `cmp` finds no difference, and `dcheck` finds both disks intact |
| `format` | 40 and 80 tracks, both sides. No bad sectors |
| Keys | Every letter, digit and sign that OS-9 can show, as typed by the emulator itself |
| The printer | `list greeting >/p` |
| The beeper | `display 7` : 1kHz |
| BASIC09, with the graphics package | The first two thirds of its demonstration in 320 x 256, and the start of it in 640 x 512 |
| The mouse | The package's own program draws a circle where it is. Every direction, and one button |

Pascal and the C compiler weren't tried.

## Elite

It starts, trades, takes off and fires, with sounds. Its two CPUs work at once.

## The disk controller

`development/tests.md` : both densities, and formatting.

## Windows

With Wine, OS-9 leaves exactly the same picture as on Linux.

## On the board

At full speed, 50 frames a second.

| | Core 0 |
| --- | --- |
| OS-9, starting | 20% |
| OS-9, waiting for a key | 9% (13% in version 1.0) |
| The demonstration | 29% to 33%, by the scene (31% at one, in version 1.0) |
| Elite's title, with both CPUs busy | 36% (42%) |
| Turbo, with OS-9 waiting | 42MHz, 24 times as fast |

## Version 1.1

All 1,258 sectors of each of the replica's six `.hfe` disks have the right checksum. OS-9 starts from the two that have it, and its `dcheck` says that all six are intact. It says the same of an empty disk from the menu, with a file copied to it. Five disks end with the same picture as in version 1.0.

## The serial port

`python3 source/tests/serial.py`, on the PC, 26th December 2026 : right. OS-9 is started with `tsmon /t1&`, and somebody logs in from the other end, sends lines of 55 characters at once, and lists directories and files. Nothing is lost. On the board nothing was connected to it.
