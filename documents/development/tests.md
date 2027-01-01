# The tests

| | Against | |
| --- | --- | --- |
| `make -C source/shared/parts/wd1793/test test` | Worked out | The disk controller, in both densities, and with both on one disk. It needs no ROM, and GitHub runs it |
| `make -C source/shared/parts/pia6821/test` | Worked out | The PIA |

The 6809 is tested in `coco-dragon`, and its test here needs `lwasm`.

Not scripts, but done by hand : pictures beside the JavaScript emulator's (`../validation.md`).

A run that ends by itself, and leaves a picture to look at :

```
build/beta -headless -speed 0 -frames 5000 -load os9.dsk -type '84/10/01 12:00:00\ndir\n' -screenshot out.ppm
```
