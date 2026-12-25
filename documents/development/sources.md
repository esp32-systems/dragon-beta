# Sources

**No code was copied from any source in the first table** : they were read for facts, or run to compare with. `hardware.md` marks where each fact is from.

| Source | What was taken from it |
| --- | --- |
| The Dragon-Beta replica board's schematic, github.com/dragonplus-electronics/Dragon-Beta | How it is connected, its clocks and its PALs |
| Dragon Data's and Vivaway's sources, github.com/prime6809/DragonBetaOS | What the registers do, the keyboard, and the 6845's settings |
| A JavaScript emulator, the owner's | What was left. It was also run, to compare pictures |

The ROMs, OS-9 and the other disks are not free to publish, and aren't in the repository.

## Code from the owner's other projects

| | From | |
| --- | --- | --- |
| `environment`, `runtime`, `scripts`, `control`, `roms`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `network`, `common`, the menu, settings and turbo | `sam-coupe`, v1.0 | Names changed, and the commands are the Beta's |
| `cpu6809`, `pia6821` | `coco-dragon`, v1.0 | |
| `wd1793` | `coco-dragon`, v1.0 | Real single density marks, and disks with both densities |

`beta` is new, but for its queues for sound and drawing, and `beta_run.c`, which are from `coco-dragon` and `sam-coupe`.

## Code by others

| | |
| --- | --- |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | The font, from the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.
