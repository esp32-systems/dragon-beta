# The machine : `components/beta`

| | |
| --- | --- |
| `beta_machine.c` | Memory, the MMU, both CPUs, reset, and running a frame. The 6809 is built into it |
| `beta_io.c` | What is at `$FC00-$FEFF`, and what the three PIAs are connected to |
| `beta_run.c` | Frames at the right speed, turbo's share, and pausing |
| `beta_video.c` | Turning lines into colours, and putting them on the display. On the board this is on core 1 |
| `beta_sound.c` | The beeper. Its changes are queued with their times, and made into samples on core 1 |
| `beta_keyboard.c` | Keys, the shift registers they are read by, gamepads, and typing by itself |
| `beta_disk.c` | The WD2797's connections, and the kinds of file |

**Memory** : each of the 16 tasks has a `BETAMAP`, 16 pointers to read from and 16 to write to. They are kept worked out as the MMU is written, so a change of task is a change of pointer. What isn't there reads as `$FF`, and what can't be written goes to a page that nobody reads.

**Two CPUs** : `_RunCPUs()` runs the DMA CPU for 32 cycles, then gives the main one those in which that left the bus alone. Mostly the DMA CPU is halted or in SYNC, and the main one runs by itself for the whole piece. When a disk's byte comes, or the main CPU does something to the DMA CPU, `CPUBreak()` ends that.

**A line** is as long as the 6845 makes it. `_Draw()` works out where its words are as it begins, and queues them with the colour map. Then `_RunFor()` runs the CPUs in pieces, that end when the disk has something to do.

**The display** : 640 x 256 or 512 is shown as 960 x 640. Two pixels are three, the middle one between them, and two lines are five.

**Turbo** : `rate` is how many of the CPUs' cycles are in each real one. It changes once a frame, to fill 95% of the time.

**Disks** are kept as whole tracks, with their marks, as the controller sees them. A track is single or double density, and formatting it can change that. Tracks that were written are put back in the file when the drives have been quiet for a second.

**Which lines are drawn.** `VIDLine()` keeps a checksum of each line, in memory on the chip, and only queues those that have changed. Copying them all to the queue, which is off the chip, took longer than making the checksums.
