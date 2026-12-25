# Dragon Beta : the hardware

What is known of the machine, for writing the emulator, and where each thing comes from :

| Mark | Source |
| --- | --- |
| [S] | The schematic : the Dragon-Beta project's KiCad files (github.com/dragonplus-electronics/Dragon-Beta, the `.zzz` is a zip), traced from the one surviving board, with its PAL equations. A script joined every sheet into one netlist, which the facts marked [S] were checked against. |
| [D] | Dragon Data's and Vivaway's own source (github.com/prime6809/DragonBetaOS : `sysdefs.128`, `os9p1_ed12.asm`, `screen_ed1.asm`, `wd2797.asm`, `gfxpack.asm`) |
| [V] | Vivaway's document on OS-9 for the Dragon 128 |
| [J] | A JavaScript emulator, the owner's too, where nothing better was found. Not checked against the board. |

Chips are named as on the board : I15 is the main 6809, I3 the DMA 6809.

## Clocks

- One 14.000MHz crystal (X2) [S]. I31 (a PAL) and I24 (a 74LS374, clocked at 14MHz) divide it.
- **E is 14 / 8 = 1.75MHz** : found by running I31's equations with I24 as its register [S].
  E and Q are each four 14MHz clocks high and four low, Q two ahead. OS-9's `TwoMHz` [D] is a
  setting of its sources, not the speed.
- The 6845's character clock is 1.75MHz if PIA 2 PB5 is 1, 0.875MHz if it is 0 [S, the same way].
- The 6551 has its own 1.8432MHz crystal (X3) [S].

## The two CPUs and the bus

- Both are 6809Es, on the same data and address buses. The DMA CPU (I3) runs from E1 and Q1, the
  board's own clocks [S].
- **The DMA CPU has the bus first** [S]. Its AVMA (it will use the bus in the next cycle) is
  latched in I19. If it is set, then in that next cycle :
  - the main CPU is taken off the bus (its TSC), and its E and Q are held (I4 : E2 = E1 and not
    the latch), so it loses exactly that cycle ;
  - the MMU's task lines are forced to 0 (I5) : **the DMA CPU always uses task 0**.
- So the main CPU loses a cycle for each cycle the DMA CPU accesses memory, and none when that is
  halted, in SYNC, or in a cycle with no access. This is the rule the JavaScript emulator uses.
- Halting : PIA 1 PA7 = 1 halts the DMA CPU (through an inverter) ; PIA 1 PB1 = 0 halts the main
  CPU [S].

### Interrupts [S]

| Line | From |
| --- | --- |
| Main IRQ | PIA 0 A ; PIA 1 A and B ; PIA 2 A and B ; the 6551 ; the expansion slots |
| Main FIRQ | PIA 0 B (HSYNC, or the keyboard PIA's CB2) |
| Main NMI | None (tied high) |
| DMA NMI | PIA 2 PA7, on its falling edge |
| DMA FIRQ | The WD2797's DRQ, or the slots' EXP-IRQ (through I16) |
| DMA IRQ | None (tied high) |

### How the DMA CPU is used [D]

- Both run the same code from reset. `DATInit` reads PIA 2's control register : 0, and it is the
  first there, the main CPU ; anything else, and it is the DMA CPU. At reset the DMA CPU is
  halted : it is let go once the main CPU has set PIA 1 up.
- It then loads S with $FFFF (which allows NMIs) and does SYNC.
- To move a sector the main CPU writes, in task 0's page 0, and pulses PIA 2 PA7 low :

  | Address | What |
  | --- | --- |
  | $35-$36 | `D.DMPort` : the port ($FCE3, the WD2797's data). Not 0 : in use |
  | $37-$38 | `D.DMMem` : the memory address |
  | $39 | `D.DMDir` : 0 port to memory, else memory to port |

- The NMI routine reads those and loops, with FIRQ masked : `SYNC`, `LDA ,X`, `STA ,U+`, `BRA`. It
  never ends : the next NMI starts it again (S is reloaded each time).
- So SYNC must end on a FIRQ that is masked, and carry on at the next instruction, and must not
  end twice for one DRQ : the `LDA ,X` reads the data register, which clears DRQ.
- A double density byte is 32us, 56 cycles.

## Memory

- 16 tasks of 16 pages of 4K, in 256 blocks (1MB). Two 93L422A static RAMs, read with the task
  and A12-A15, give A12-A19 [S].
- Blocks $00-$3F are the 256K on the board ; RAM can go up to $BF (768K) ; $C0 is what OS-9 uses
  for "no block", so nothing may be there [D].
- The ROM is chosen when A14 to A19 are all 1 : blocks $FC-$FF, 16K [S].
- **I/O is at $FC00-$FEFF in every map** : the decoder (I6) takes A12-A15 from the CPUs, before
  the MMU [S]. $FF00-$FFFF follows the map. (OS-9 also puts block $FF in page 15 of every map.)
- PIA 2 port A [D, J] :

  | Bit | |
  | --- | --- |
  | 0-3 | Task |
  | 4-5 | Inputs |
  | 6 | 1 : the fixed map, the top 64K ($F0000 + address). So at reset the ROM is at $C000 |
  | 7 | The DMA CPU's NMI (falling edge) |

- The page registers are at $FE00-$FE0F, for the task selected, and repeat through $FExx. They
  cannot be read back : the RAMs' outputs go only to the address lines [S].

## I/O

A PIA's four addresses are A data (or direction), A control, B data, B control.

| Address | What | [S] |
| --- | --- | --- |
| $FC00-$FC1F | Decoded, not used on the board | |
| $FC20-$FC23 | PIA 0 (I46) | A2 = 0 |
| $FC24-$FC27 | PIA 1 (I63) | A2 = 1 |
| $FC40-$FC5F | **6551** (I97) : data, status, command, control | |
| $FC60-$FC7F | Decoded, not used on the board | |
| $FC80-$FC9F | 6845 (I36) : address, data | |
| $FCA0-$FCBF | Colour map (I59, a 74LS670) : 4 of 4 bits | |
| $FCC0-$FCDF | PIA 2 (I28) | |
| $FCE0-$FCFF | WD2797 (I62) : command / status, track, sector, data | |
| $FDxx | The expansion slots ; OS-9 has a hard disk here (`HPort`) [D] | |
| $FExx | MMU | |

The serial chip is settled : the board has an SY6551A, and OS-9's driver is `ACIA51`. Vivaway's
document calls it a 6850 [V], which this board does not have.

### PIA 0 ($FC20) : printer and keyboard [S]

| Pin | What |
| --- | --- |
| PA0-7 | Printer data, through a buffer (PIA 1 PB7 its direction) |
| CA1, CA2 | Printer acknowledge, strobe |
| PB0, PB1, PB7 | Printer status |
| PB2 | Keyboard : any key in this row |
| PB4 | Keyboard : clock, and data out to the row selector |
| PB5 | Keyboard : data in |
| PB3 | Goes nowhere else on the schematic (its net is called `Video_unk_2`) |
| PB6 | Drive status (ready), 0 is ready [J] : pin 26 of the drive's connector, inverted |
| CB1 | HSYNC from the 6845 |
| CB2 | Keyboard : load |

### PIA 1 ($FC24) : disk select, beeper, mouse [S]

| Pin | What |
| --- | --- |
| PA0-1 | Drive number, inverted [D] |
| PA2 | Head load |
| PA4 | Motor, 0 is on |
| PA5 | Precompensation on |
| PA6 | Density : 0 is double. (`sysdefs.128`'s comment has it the other way ; the driver clears it for double) |
| PA7 | 1 halts the DMA CPU |
| CA1, CA2 | Mouse : movement pulses, x and y |
| PB0 | Beeper |
| PB1 | 0 halts the main CPU |
| PB2, PB3 | Mouse buttons |
| PB4, PB5 | Mouse directions |
| PB6, CB1, CB2 | The expansion slots only |
| PB7 | Printer buffer's direction |

### PIA 2 ($FCC0) : MMU and graphics control

Port A is above. CA1 is the WD2797's INTRQ ; CB2 is VSYNC, OS-9's 50Hz clock [D]. CB1 is the light
pen's strobe [S].

Port B, `GCtrl` :

| Bit | What |
| --- | --- |
| 0 | Text : every colour bright |
| 1 | Text : character set 2 |
| 2 | 640 pixels from 16 bits ("hi-res") |
| 3 | 1 text, 0 graphics |
| 4 | Graphics : through the colour map ; 0 for 16 colours |
| 5 | The fast character clock |
| 6, 7 | Text : the top two bits of the 6845's address, so which 32K of the first 128K |

Values the software uses [D] : $08 40 columns, $2C 80 columns ; graphics $10 (320 x 256, 4 colours),
$20 (320 x 256, 16), $14 (640 x 512, 2), $34 (640 x 512, 4).

## The keyboard

Ten rows of seven, read serially [D, `T.GetRGS`] :

- CB2 set to strobe by itself ($2C) while PB4 is high shifts 1s through the row selector ; then a 0
  is shifted in, and moves on a row for each CB2 pulse ($34, $3C). The pulse also loads that row.
- If PB2 says there is a key in the row, seven pulses of PB4 bring its bits to PB5, bit 6 first.

| Row | Bit 0 | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | SHIFT | ALT (FUNCTION) | CLEAR | 8 | CTRL | CAPS | ESC |
| 1 | b | j | i | 9 | u | h | 7 |
| 2 | n | k | o | 0 | y | g | 6 |
| 3 | m | l | p | - | t | f | 5 |
| 4 | , | ; | @ | ^ | v | d | 4 |
| 5 | . | : | \ | [ | r | s | 3 |
| 6 | / | ENTER | DELETE | ] | c | x | SPACE |
| 7 | pad * | pad 7 | pad 4 | pad 1 | e | z | 2 |
| 8 | pad 0 | pad 8 | pad 5 | pad 2 | w | a | 1 |
| 9 | pad # | pad 9 | pad 6 | pad 3 | q | TAB | pad . |

Shifted numbers are the Dragon's (SHIFT 2 is "), but SHIFT 0 is _ ; the tables are in
`screen_ed1.asm`.

## Video

The 6845 reads 16 bits at a time, from the first 128K, between the CPUs' accesses : it takes no
time from them [S, J].

| Mode | R0 | R1 | R2 | R3 | R4 | R5 | R6 | R7 | R8 | R9 | R10 | R11 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Text 80 | 111 | 80 | 90 | $3A | 30 | 2 | 25 | 27 | $50 | 9 | $60 | 9 |
| Text 40 | 55 | 40 | 46 | $35 | 30 | 2 | 25 | 27 | $50 | 9 | $60 | 9 |
| 320 x 256, 4 | 56 | 40 | 43 | $3A | 38 | 0 | 32 | 34 | 0 | 7 | $20 | 0 |
| 320 x 256, 16 | 111 | 80 | 89 | $3A | 38 | 0 | 32 | 34 | 0 | 7 | $20 | 0 |
| 640 x 512, 2 | 56 | 40 | 43 | $3A | 76 | 0 | 64 | 68 | 3 | 6 | $20 | 0 |
| 640 x 512, 4 | 111 | 80 | 89 | $3A | 76 | 0 | 64 | 68 | 3 | 6 | $20 | 0 |

(From `screen_ed1.asm` and `gfxpack.asm` [D].) Text is 112 cycles a line (64us) and 312 lines :
50.08Hz. The 4 and 2 colour modes with R0 of 56 are 114 cycles a line.

- **Text** : byte address = 2 x (MA + GCtrl bits 6 and 7 as bits 14 and 15). The even byte is the
  character, the odd the attribute : bit 7 flash, 6 underline (or double height, in character set
  2 [J]), 5-3 foreground, 2-0 background. Characters are 8 x 10, 16 bytes each in the ROM.
  The text PALs' equations (I38 and I48) were run for every attribute, line, flash and cursor state
  of both sets, double height apart : they give these colours, with underline on line 9, flash and
  the cursor each swapping foreground and background.
- **Graphics** : word address = (MA & $1FFF) x 8 + RA (bits 0-2) : the bytes of a character cell
  are together [S, J].
  - 4 colours : 8 pixels from a word ; the odd byte's bit and the even byte's bit make an entry in
    the colour map.
  - 16 colours : 4 pixels from a word ; colour bits 0 to 3 from the even byte's low nibble, its
    high nibble, the odd byte's low, its high [J, and `CMASK4` in D].
  - 2 colours : 16 pixels from a word, the even byte first [J].
- Colours : bit 0 red, 1 green, 2 blue, 3 bright. What bright gives (the guns that are off at
  about 90 of 255) is the JavaScript emulator's reading of the resistors [J].

- **Light pen** : two comparators (I104) set a flip-flop (I105), which strobes the 6845's light pen
  input and PIA 2 CB1 ; VSYNC clears it [S]. OS-9 then reads the 6845's registers 16 and 17 [D]. Not emulated.

## Disks

- The WD2797's side output picks the side (bit 1 of the command), not a PIA [S]. Its READY is tied
  on ; the drive's own is on PIA 0 PB6. DRQ goes to the DMA CPU, INTRQ to PIA 2 CA1.
- Commands OS-9 uses [D] : $08 restore, $18 seek, $48 step in, $88 read, $A8 write, $F0 write
  track, $D0 terminate ; with the step rate, and $02 for side 1.
- Formats [V] : the standard one has track 0 side 0 in single density with 10 sectors, and all
  others in double with 16, numbered from 0, 256 bytes. Others : all double, 18 sectors from 1 (as a
  Dragon 64) ; all single, 10 ; 128 byte sectors. 40 or 80 tracks, one side or two.
- Dragon Data's disks here are 80 tracks, one side : 1280 sectors as raw images.

## Not yet known

- What PIA 0's PB3 was for.
- The exact levels of the bright colours (above).
- Double height : its latches in I38 have not been run, only read in [J].
