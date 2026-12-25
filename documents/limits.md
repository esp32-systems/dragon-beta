# What it doesn't do

## What it hasn't got

- **The serial port**. OS-9 can open `/t1`, and what is sent goes nowhere.
- The light pen, and anything in the expansion slots, such as a hard disk.
- Disks with 18 sectors on a track, as only the sectors. A `.dmk` of one can be used.
- `.hfe` files.
- A new empty disk can't be made from the menu : `usage.md` says how to make one.

## What differs

- **The disk drive's motor and head** take no time, so the first access to a disk is a little quicker.
- A line's picture is read from memory all at once, when it begins. So a program that changes a colour in the middle of a line changes it from the next.
- 512 lines are all drawn in each frame. A real one draws every other line, so its picture shakes.
- While OS-9 changes from text to graphics, one frame can be a mixture of both. Whether a real one's is the same mixture isn't known.
- A single density track in a file doesn't say which bytes are marks. The controller here takes a byte as one if two zeros are before it.
- How bright the colours are, when they are bright, is worked out from the circuit and hasn't been seen.
- The beeper goes on and off, with nothing for the shape of a loudspeaker's sound.
