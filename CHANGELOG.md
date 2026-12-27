# Changelog

What changes in each version of SugarboxV2. The emulation core is [CPCCore](https://github.com/Tom1975/CPCCore).

- [Next version](#next-version)
- [2.3.2](#232--23122026)
- [2.3.1](#231--19122026)
- [2.3.0](#230--18122026)
- [2.2.0](#220)
- [2.1.1](#211)
- [2.0.4](#204)
- [2.0.3](#203)
- [2.0.2](#202--29112023)
- [2.0.1](#201--26052023)
- [2.0.0](#200--13042023)

---

## Next version

### SDL frontend

- **Steam and gamescope** ([docs/STEAM.md](docs/STEAM.md)): full screen, everything in one window, larger texts and
  joystick 1 on the gamepad, by itself in gamescope or with `--steam`.
- **Gamepad menu** (Start, or Back, View, Select): media browser, CPC keyboard, tape recorder, one saved state per media,
  all the menus and the settings. Files, questions and texts (with a keyboard on the screen) need no mouse either, and the
  right stick moves a pointer.
- A gamepad plugged in is joystick 1 by default.
- Fire 1 of the joysticks is the bit 4 of the keyboard matrix line, instead of the bit 6 (fire 3).
- `--fullscreen` option.
- Loading a disk or a tape from the command line no longer crashes.
- Sugarbox can be started from any folder, and keeps its settings when its folder is read only (AppImage): they go to
  the folder of the user.
- Linux: also as a `.tar.gz` archive.

---

## 2.3.2 — 23/12/2026

### Emulation

- **CRTC 0**:
  - the skew of R8 switches the R6 = 0 alternation of picture and border bytes off (CRTC LAB light beam demo);
  - R5 additional lines: when C4 = R4 but the line ends without C9 = R9, the next C9 is still compared with R5, as
    measured by the CRTC LAB;
  - R6 = 0 with R0 = 0 borders the whole frame;
  - a VSYNC blocked by R7 is allowed again at a line start only;
  - interlace video mode with an odd R9: the extra line of the even rows comes from the C9 = R9 match of the line
    before, and R8 = 0 written on that line ends the row.
- **CRTC 0 and 2**: R6 = 0 on the first line of the frame gives one border byte, then one picture byte.
- **CRTC 1**:
  - with R6 = 0, the border can only be cancelled if C4 = R6 = 0 was already true on the last character of the
    previous frame;
  - a HSYNC ending on C0 = R2 gives a second HSYNC to the Gate Array, which takes the mode again.
- **CRTC 1 and 2**: R4 or R9 written on the last character of a line (C0 = R0) still makes it the last line.
- **CRTC 2**:
  - C4 = R7 on the last character of a VSYNC no longer starts a second one;
  - the additional lines (R5) go on after the last row, and the last one loads R12/R13;
  - interlace video mode: the row address follows each row, and the additional interlace line shows the next row.
- **CRTC 3 and 4**:
  - R3 written while the HSYNC ends makes it longer (provisional model, to be measured);
  - status register 2: bits 4 and 5 are the outputs of the C9 comparators, in interlace video mode too.
- **Gate Array**: a 1 µs HSYNC ended by an OUTI no longer lets the mode change through.
- **Disk controller**, found with Kevin Thacker's acid `fdctest`:
  - SENSE INTERRUPT STATUS without a pending interrupt gives exactly #80;
  - SCAN: the result phase comes when the sector is not found, and a byte #FF from the CPU matches any byte;
  - FORMAT with a GAP 3 length of 0 ends (256 bytes, provisional model); without a disk, it gives the track, 2^N, SC
    and N;
  - ST0 gives the head of the command, also on a single sided drive;
  - an overrun ends in a result phase.
- **Disk controller**, found with breiztiger's `FDCTOUT` (251 commands checked on a real 6128):
  - the data mark is searched in a window after the ID, and only the first mark found counts (missing or deleted
    mark, a second preamble, a sector over the index);
  - N = 0 reads 80 bytes and writes 128;
  - a bad ID CRC, a track over the last one and the index pulse give the results of a real 6128 (ND, MA, DE, C);
  - FORMAT ends at the index, READ ID and FORMAT give C = the present cylinder;
  - SEEK and RECALIBRATE take the real step time: (16 - SRT) x 2.048 ms per track (`FDCTEMPS`), the head moves at
    the step pulse, and a drive not ready during a seek ends it with NR.
  - a data byte read late drops the next one and the sector ends on a data CRC error; OR comes only from 34 us
    (`FDCTEMPS`, provisional model).
  - after a motor cut, the drive is READY again on the second index pulse; a cut shorter than 1 ms is filtered
    (`FDCTEMPS`, provisional model);
  - the index pulse also goes by on an unformatted track of the image (Puffy's Saga, face B);
  - the data register read in the command phase gives the command code, not ST3 (`FDCTEMPS`, provisional model).

### Reliability

- The memory of a disk or tape image is freed when it is ejected or replaced (it was kept until the end, a few MB at
  each disk change); checked with AddressSanitizer on the disk, tape and loader tests.
- VOC tapes: the loader no longer reads past the end of the file.

### Frontends

- Loading a snapshot while the emulation runs no longer opens the debugger window (SDL), nor tells a debug client that
  the emulation has stopped.
- CSL scripts (`-s`, menu, drag and drop) run on the CPCCore interpreter, the one of the tests (CSL 1.5, SSM 1.2:
  `{...}` key groups, `\(KOF)`, `wait_ssm`, `wait_vsync`...): the old one of the application is gone. A script runs
  at the speed of the emulation, with the screen, the sound and the menus alive; `--csl_full_speed` runs it as fast
  as possible.

### Tests

- The test ROM of the [CRTC LAB](https://github.com/lambdamikel/cpc-crtc-lab) runs on CRTC 0, 1 and 2.
- SHAKER: 2197 of the 2248 screens match the photos of real CPCs (CRTC 0 to 4). The 51 left are waiting for a
  measure on a real machine, or have no photo.
- The acid `fdctest` no longer hangs and runs through its whole table (22 tests pass, work in progress).
- breiztiger's `FDCTOUT`: its 251 disk controller tests pass, as on a real 6128.
- `CPCCORE_TEST_RECORD_DIR` saves the picture a screen test can find, to make a reference again (animated screens too).

### Documentation

- Shorter README, with a page per subject: [original dumps](docs/DUMPS.md), [accuracy](docs/ACCURACY.md),
  [display](docs/DISPLAY.md), [peripherals](docs/DEVICES.md), usage, debugging, build. Screenshots.

---

## 2.3.1 — 19/12/2026

### Fixes (macOS)

- SDL frontend, when built on macOS: sharp picture on Retina screens, and the CRT shaders run through Vulkan (MoltenVK).
- The build works with Qt 6.12, and the README explains the Homebrew `fmt` conflict.

---

## 2.3.0 — 18/12/2026

### Display

- **Display shaders** (SDL frontend), each one with its settings:
  - CRT monitor;
  - scanlines;
  - shadow mask;
  - curvature;
  - phosphor persistence.
- Presets: Sharp, Scanlines, CTM644, GT65 and Custom, with a live preview.
- **Shift+F12** saves the picture as shown, shaders included.

### SDL frontend

- New look: Roboto font, new colours, toolbar with vector icons, notifications.
- Media browser: disk catalogue, RUN a file with a click, recent media, a disk dropped on drive A or B.
- Drive panel, tape recorder (counter, blocks), virtual CPC keyboard.
- French interface.
- Fix: screenshots go to `./Screenshots` when there is no pictures folder.

### Peripherals

- The 50 pin expansion connector is modelled.
- Each device has its own settings.
- MF2 button.

See [Peripherals](docs/DEVICES.md) for the list and the limits of each device.

### Emulation

- **CPC+**:
  - Sonic GX no longer freezes: the interrupt controller keeps one request per source;
  - Sonic GX bonus stage fixed: the DMA reads DCSR 2 µs after the HSYNC;
  - an ink written by OUT is taken on the Mode 2 pixel 5 of the µs, as on a real 6128 Plus;
  - PPI: control port read, port A in input;
  - fixes found with Roudoudou's cartridges.
- **Gate Array**: with a CRTC 1, the interrupt reaches the Z80 3 pixels after the HSYNC pin.
- **Tape**: input stage of the WAV files.
- **Disk**:
  - the loaders (DSK, HFE, .tap) stay inside the buffer they load;
  - the autorun picks the right program on more disks (CP/M boot disks, empty or unreadable files, decoy catalogues).
- **Keyboard**: a pasted upper case or shifted character is typed with SHIFT pressed first, as the firmware expects.
- **Speed**: the video and monitor code of the core run faster, with the same output.

### Debugger

- Debug server: joystick command.

### Fixes

- A Plus cartridge path written with `\` or `/` loads on every system.
- CSL scripts: the emulation goes on after a script given with `-s`; `snapshot`, `key_output`, `key_delay` and the
  directories work as specified.

### Tests

- Real machine test disks, with their photos.
- Every old game test runs again.

---

## 2.2.0

### New

- **SDL3 frontend** (Windows, Linux): settings window, gamepads, scaling, debugger windows. One package per
  frontend: SugarboxV2Qt and SugarboxV2SDL.
- **G-Sync mode**: frames paced on the display, sound resampled to follow.
- **CTM644 monitor model**: the horizontal AFC follows the sync pulses.

### Emulation

- **CRTC** reworked for the five types (0 to 4), following the *Amstrad CPC CRTC Compendium* and checked against
  SHAKER screens photographed on real machines.
- **Gate Array, interrupts and I/O**: inks, mode changes, VSYNC and INT timings, PAL and bus conflicts.
- **CPC+ / GX4000**: GX4000 console, ASIC DMA sequencer, malformed cartridges refused.
- **Tape**: new input model and drive start-up; Speedlock loaders fixed.
- **Disk**: FDC status and FORMAT fixes.
- **Snapshots**: the real CPC type is saved; CRTC and PSG states fixed.

### Fixes

- Invalid debug requests no longer close the emulator.
- CSL escape keys, `reset soft`, freezes of the tape and snapshot commands.
- Power on no longer leaves the previous picture or colours; sound no longer blocks the emulation.
- CRTC dialog and debug server; vertical pulse in lines on the CRTC 1.
- The version given by the release build is used.

### Thanks

- **Romain Tisserand** ([rtissera](https://github.com/rtissera)), in CPCCore: GX4000 console, engine save states,
  snapshot fixes (real CPC type, CRTC and PSG state, .SNA in memory), cartridge loading checks, parallel tests, tape
  recording, PlayCity and Z84C30 fixes.

Some behaviours are deduced from measures and not proven yet: see
[the real CPC test list](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md).

---

## 2.1.1

- VS Code debug adapter (DAP) for Z80 / Amstrad CPC development: breakpoints, registers, stack, disassembly, memory
  read and write, launch and attach modes.
- GDB-compatible debug interface.
- Debugger: hexadecimal memory editor, memory video view.
- FDC, Tape, PPI and ASIC debug panels.
- Remote commands: `insertTape`, `sendKey`.
- Differential snapshot load.
- Fix: disassembly view (native view removed, PC arrow in the right place).
- Fix: drag and drop crash on Windows when a file is loaded during debug.
- CI and build fixes.

## 2.0.4

- The speed limit set is checked.

## 2.0.3

- Memory debug windows (up to 4).
- CRTC debug window.

## 2.0.2 — 29/11/2023

- Qt 6.5.1; 64 bits builds only.
- CSL scripts, SSM opcodes.
- Tape counter.
- Screenshot command.
- Command line options: `-d` (debug), `-s` (CSL script), `-cfg` (configuration), `-cart` (cartridge to load).

## 2.0.1 — 26/05/2023

- Debugger: disassembly, registers, memory.
- Status toolbar: sound control, tape and disk shortcuts.

## 2.0.0 — 13/04/2023

- First V2 release, with automatic builds.
