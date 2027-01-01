# The rest

- What all the emulators share (the display, USB, storage, network and so on) is a submodule, `source/shared`, from https://github.com/esp32-systems/components. Clone with `--recurse-submodules`, or the build fetches it. A part in `source/components` is used before one that is there.
- `cpu6809`, `pia6821` : from `coco-dragon`. `cpu_execute.h` is included by `beta_machine.c`, after it has said how memory is read and written, so there is no call for each access. The debugger has both CPUs, and F3 changes between them. Its two spare lines are the MMU's pages for each.
- `wd1793` : the disk controller. `is2797` makes it the Beta's. `isMixed` is a disk with tracks of either density.
- `display`, `keyboard`, `hid`, `usb`, `storage`, `sound`, `network`, `roms` and `common` : from `sam-coupe`, with only names changed. `source/runtime` is what stands in for the board on the PC, with SDL3.
- `source/beta/main.c` has the options and the main loop, `input.c` the special keys, gamepads and typing, `menu.c` the menu, and `settings.c` what is kept.
- `control` answers `scripts/control.py`, by USB or by TCP.
- A new library part goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.
